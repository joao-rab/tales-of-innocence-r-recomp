#ifndef INNOCENCE_FASTFORWARD_H
#define INNOCENCE_FASTFORWARD_H

enum { FAST_FORWARD_MIN = 110, FAST_FORWARD_DEFAULT = 200, FAST_FORWARD_MAX = 300 };

static inline int fast_forward_target(int percent) {
	if (percent < FAST_FORWARD_MIN) return FAST_FORWARD_MIN;
	return percent > FAST_FORWARD_MAX ? FAST_FORWARD_MAX : percent;
}

#ifdef __cplusplus
extern "C" {
#endif

int display_speed_percent(void);
int display_set_speed_percent(int percent);

#ifdef __cplusplus
}
#endif
#endif
