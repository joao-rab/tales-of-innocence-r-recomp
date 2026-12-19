#ifndef RECOMP_AUDIO_TEMPO_H
#define RECOMP_AUDIO_TEMPO_H

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Waveform similarity overlap-add for the Vita's mono and stereo PCM output.
 * Positions advance on the input timeline at the requested tempo. A local
 * search aligns adjacent grains before crossfading at the original sample rate. */
enum { TEMPO_MAX_HOP = 1536, TEMPO_INPUT_CAPACITY = 4 * TEMPO_MAX_HOP, TEMPO_MAX_CHANNELS = 2 };

typedef struct {
	int16_t input[TEMPO_INPUT_CAPACITY * TEMPO_MAX_CHANNELS];
	int16_t tail[TEMPO_MAX_HOP * TEMPO_MAX_CHANNELS];
	unsigned used, position, hop, search, channels, percent;
	int started;
} AudioTempo;

typedef void (*AudioTempoOutput)(void *context, const int16_t *pcm, unsigned frames);

static void audio_tempo_reset(AudioTempo *tempo, unsigned rate, unsigned channels, unsigned percent) {
	tempo->hop = rate * 16ull / 1000;
	if (tempo->hop < 2) tempo->hop = 2;
	if (tempo->hop > TEMPO_MAX_HOP) tempo->hop = TEMPO_MAX_HOP;
	tempo->search = tempo->hop / 2;
	tempo->channels = channels;
	tempo->percent = percent;
	tempo->used = tempo->position = 0;
	tempo->started = 0;
}

static unsigned audio_tempo_match(const AudioTempo *tempo, unsigned center) {
	/* Check each channel together so stereo phase and imaging stay aligned.
	 * Sample at most 192 frames per candidate in the coarse pass. */
	unsigned ch = tempo->channels, hop = tempo->hop, stride = (hop + 191) / 192;
	double tail_energy = 0;
	for (unsigned frame = 0; frame < hop; frame += stride) {
		for (unsigned c = 0; c < ch; ++c) {
			double sample = tempo->tail[frame * ch + c];
			tail_energy += sample * sample;
		}
	}
	if (tail_energy == 0) return center;

	unsigned radius = tempo->search;
	unsigned first = center >= radius ? center - radius : 0, last = center + radius;
	unsigned best = center;
	double best_score = -2;
	unsigned step = (radius + 95) / 96;
	for (unsigned pos = first; pos <= last; pos += step) {
		const int16_t *head = tempo->input + pos * ch;
		double dot = 0, energy = 0;
		for (unsigned frame = 0; frame < hop; frame += stride) {
			for (unsigned c = 0; c < ch; ++c) {
				unsigned i = frame * ch + c;
				double sample = head[i];
				dot += sample * tempo->tail[i];
				energy += sample * sample;
			}
		}
		/* Prefer nominal timing where several candidates are equally similar. */
		double distance = abs((int)pos - (int)center) / (double)radius;
		double score = (energy > 0 ? dot / sqrt(energy * tail_energy) : 0) - 0.04 * distance;
		if (score > best_score) {
			best = pos;
			best_score = score;
		}
	}
	return best;
}

static void audio_tempo_push(AudioTempo *tempo, const int16_t *pcm, unsigned frames,
                            AudioTempoOutput output, void *context) {
	unsigned hop = tempo->hop, ch = tempo->channels;
	while (frames) {
		unsigned room = TEMPO_INPUT_CAPACITY - tempo->used;
		unsigned count = frames < room ? frames : room;
		memcpy(tempo->input + tempo->used * ch, pcm, count * ch * sizeof(*pcm));
		tempo->used += count;
		pcm += count * ch;
		frames -= count;

		for (;;) {
			unsigned center = tempo->position / 100;
			unsigned lookahead = tempo->started ? tempo->search : 0;
			if (tempo->used < center + lookahead + 2 * hop) break;
			unsigned pos = tempo->started ? audio_tempo_match(tempo, center) : center;
			const int16_t *grain = tempo->input + pos * ch;
			if (tempo->started) {
				/* The next grain shares one hop with the previous one's saved tail. */
				for (unsigned f = 0; f < hop; ++f) {
					for (unsigned c = 0; c < ch; ++c) {
						unsigned i = f * ch + c;
						int mix = tempo->tail[i] * (int)(hop - f) + grain[i] * (int)f;
						tempo->tail[i] = (int16_t)(mix / (int)hop);
					}
				}
				output(context, tempo->tail, hop);
			} else {
				output(context, grain, hop);
				tempo->started = 1;
			}
			memcpy(tempo->tail, grain + hop * ch, hop * ch * sizeof(*pcm));

			/* Keep the nominal position independent of waveform alignment.
			 * Retain enough history to search on both sides of the next position. */
			tempo->position += hop * tempo->percent;
			unsigned drop = tempo->position / 100 - tempo->search;
			if (drop > tempo->used) drop = tempo->used;
			tempo->used -= drop;
			tempo->position -= drop * 100;
			memmove(tempo->input, tempo->input + drop * ch, tempo->used * ch * sizeof(*pcm));
		}
	}
}

#endif
