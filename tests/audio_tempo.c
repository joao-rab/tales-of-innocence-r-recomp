/* Check pitch, duration and stereo alignment at different input block sizes. */
#include "audio_tempo.h"
#include <assert.h>
#include <stdio.h>

typedef struct {
	unsigned channels, frames, crossings[2];
	int16_t previous[2];
	uint32_t hash;
} Capture;

static void capture(void *context, const int16_t *pcm, unsigned frames) {
	Capture *result = context;
	for (unsigned f = 0; f < frames; ++f) {
		for (unsigned c = 0; c < result->channels; ++c) {
			int16_t sample = pcm[f * result->channels + c];
			if (result->previous[c] <= 0 && sample > 0) ++result->crossings[c];
			result->previous[c] = sample;
			result->hash = result->hash * 16777619u ^ (uint16_t)sample;
		}
	}
	result->frames += frames;
}

static Capture play(unsigned rate, unsigned channels, unsigned speed, unsigned block) {
	const double freq[2] = {440, 660};
	AudioTempo tempo;
	Capture result = {.channels = channels};
	int16_t input[1536 * 2];
	const unsigned total = 2 * rate;
	audio_tempo_reset(&tempo, rate, channels, speed);
	for (unsigned pos = 0; pos < total;) {
		unsigned take = total - pos < block ? total - pos : block;
		for (unsigned f = 0; f < take; ++f) {
			for (unsigned c = 0; c < channels; ++c)
				input[f * channels + c] = (int16_t)(8000 * sin(6.283185307179586 * freq[c] * (pos + f) / rate));
		}
		audio_tempo_push(&tempo, input, take, capture, &result);
		pos += take;
	}
	assert(result.frames > 0);
	double expected_frames = (double)total * 100 / speed;
	/* Streaming retains up to a few grains of lookahead. */
	assert(fabs(result.frames - expected_frames) <= 3 * tempo.hop);
	for (unsigned c = 0; c < channels; ++c) {
		double measured = (double)rate * result.crossings[c] / result.frames;
		assert(fabs(measured - freq[c]) < freq[c] * 0.025);
	}
	return result;
}

int main(void) {
	for (unsigned speed = 110; speed <= 300; speed += 10) {
		play(44100, 1, speed, 137);
		Capture a = play(48000, 2, speed, 257);
		Capture b = play(48000, 2, speed, 1536);
		assert(a.frames == b.frames && a.hash == b.hash);
	}
	puts("Audio tempo: duration, pitch, stereo and streaming tests passed");
	return 0;
}
