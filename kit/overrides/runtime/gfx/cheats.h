#ifndef INNOCENCE_CHEATS_H
#define INNOCENCE_CHEATS_H

#ifdef __cplusplus
extern "C" {
#endif

#define CHEATS_PATH "cheats/PCSG00009.psv"

typedef struct {
    char name[128];
    const char *error;
    int enabled;
} InnocenceCheat;

const char *innocence_cheats_reload(void);
int innocence_cheats_count(void);
InnocenceCheat innocence_cheat_info(int index);
void innocence_cheat_enable(int index, int enabled);

#ifdef __cplusplus
}
#endif
#endif
