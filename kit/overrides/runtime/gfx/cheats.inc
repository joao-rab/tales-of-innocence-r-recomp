/* Included by display.c so the same runtime overrides work in both build pipelines. */
#include <ctype.h>
#include <errno.h>
#include "cheats.h"

enum { CHEAT_LIMIT = 128, CHEAT_COMMAND_LIMIT = 200, CHEAT_WRITE_LIMIT = 4096 };

typedef struct {
    uint32_t address, value, address_step, value_step;
    unsigned width, repeats;
} CheatWrite;

typedef struct {
    InnocenceCheat info;
    unsigned count, write_count;
    CheatWrite writes[CHEAT_COMMAND_LIMIT];
} CheatGroup;

static CheatGroup cheat_groups[CHEAT_LIMIT];
static int cheat_count;
static pthread_mutex_t cheat_lock = PTHREAD_MUTEX_INITIALIZER;

/* Writable PT_LOAD of the JP 1.00 eboot (0x8116f000, memsz 0x151fc). Vita firmware and heap
 * addresses from codes for the original system have a different layout here. */
static int cheat_data_address(uint64_t address, unsigned width) {
    return address >= 0x8116f000u && address <= 0x811841fcu - width;
}

static int cheat_hex(char **cursor, unsigned width, uint32_t *value) {
    char *p = *cursor;
    uint32_t parsed = 0;
    while (width--) {
        unsigned char c = (unsigned char)*p++;
        if (c >= '0' && c <= '9') c -= '0';
        else if (c >= 'a' && c <= 'f') c -= 'a' - 10;
        else if (c >= 'A' && c <= 'F') c -= 'A' - 10;
        else return 0;
        parsed = (parsed << 4) | c;
    }
    if (*p && !isspace((unsigned char)*p)) return 0;
    while (isspace((unsigned char)*p)) p++;
    *cursor = p;
    *value = parsed;
    return 1;
}

static CheatWrite *cheat_pending_series(CheatGroup *group) {
    if (!group->count) return NULL;
    CheatWrite *last = &group->writes[group->count - 1];
    return last->repeats ? NULL : last;
}

static void cheat_finish_series(CheatGroup *group, CheatWrite *write, unsigned repeats,
                                uint32_t address_step, uint32_t value_step) {
    if (!repeats || repeats > CHEAT_WRITE_LIMIT - group->write_count) {
        group->info.error = "Invalid series repeat count or too many writes";
        return;
    }
    uint64_t last = write->address + (uint64_t)(repeats - 1) * address_step;
    if (!cheat_data_address(last, write->width)) {
        group->info.error = "Address is outside the supported game data";
        return;
    }
    write->repeats = repeats;
    write->address_step = address_step;
    write->value_step = value_step;
    group->write_count += repeats;
}

static void cheat_parse_write(CheatGroup *group, char *line) {
    if (group->info.error) return;
    uint32_t opcode, address, value;
    if (*line++ != '$' || !cheat_hex(&line, 4, &opcode) || !cheat_hex(&line, 8, &address) ||
        !cheat_hex(&line, 8, &value) || *line) {
        group->info.error = "Invalid code line";
        return;
    }
    CheatWrite *pending = cheat_pending_series(group);
    if (pending) {
        /* The continuation fields are repeat count, byte stride and value increment. */
        cheat_finish_series(group, pending, opcode, address, value);
        return;
    }
    int series = opcode == 0x4001 || opcode == 0x4101 || opcode == 0x4201;
    if (!series && opcode != 0x0000 && opcode != 0x0100 && opcode != 0x0200) {
        group->info.error = "Unsupported VitaCheat instruction";
        return;
    }
    unsigned width = 1u << ((opcode >> 8) & 3u);
    if (!cheat_data_address(address, width)) {
        group->info.error = "Address is outside the supported game data";
        return;
    }
    if (group->count == CHEAT_COMMAND_LIMIT || group->write_count == CHEAT_WRITE_LIMIT) {
        group->info.error = "Too many code lines or writes";
        return;
    }
    group->writes[group->count++] = (CheatWrite){
        .address = address, .value = value, .width = width, .repeats = series ? 0u : 1u,
    };
    if (!series) group->write_count++;
}

static const char *cheat_read_file(FILE *file) {
    char buffer[512];
    CheatGroup *group = NULL;
    unsigned lines = 0;
    while (fgets(buffer, sizeof buffer, file)) {
        if (++lines > CHEAT_LIMIT * (2 * CHEAT_COMMAND_LIMIT + 2)) return "Cheat file is too large.";
        if (strlen(buffer) == sizeof buffer - 1 && !strchr(buffer, '\n')) return "A cheat file line is too long.";
        char *line = buffer;
        if (lines == 1 && !strncmp(line, "\xef\xbb\xbf", 3)) line += 3;
        while (isspace((unsigned char)*line)) line++;
        if (!*line || *line == '#') continue;
        int header = (!strncmp(line, "_V0", 3) || !strncmp(line, "_V1", 3)) && isspace((unsigned char)line[3]);
        if (header) {
            if (cheat_count == CHEAT_LIMIT) return "Too many cheat entries.";
            group = &cheat_groups[cheat_count++];
            group->info = (InnocenceCheat){0};
            group->count = group->write_count = 0;
            line += 3;
            while (isspace((unsigned char)*line)) line++;
        } else {
            char *comment = strchr(line, '#');
            if (comment) *comment = '\0';
        }
        size_t length = strlen(line);
        while (length && isspace((unsigned char)line[length - 1])) line[--length] = '\0';
        if (header) {
            if (!length || length >= sizeof group->info.name) group->info.error = "Invalid cheat name";
            snprintf(group->info.name, sizeof group->info.name, "%s", length ? line : "Unnamed cheat");
        } else if (group) {
            cheat_parse_write(group, line);
        }
    }
    if (ferror(file)) return "Could not read the cheat file.";
    for (int i = 0; i < cheat_count; i++) {
        CheatGroup *entry = &cheat_groups[i];
        if (entry->info.error) continue;
        if (cheat_pending_series(entry)) entry->info.error = "Missing series parameter line";
        else if (!entry->count) entry->info.error = "No supported code lines";
    }
    return cheat_count ? NULL : "No cheat entries found.";
}

const char *innocence_cheats_reload(void) {
    pthread_mutex_lock(&cheat_lock);
    cheat_count = 0;
    FILE *file = fopen(CHEATS_PATH, "rb");
    const char *error = file ? cheat_read_file(file) :
        (errno == ENOENT ? "Cheat file not found." : "Could not open the cheat file.");
    if (file) fclose(file);
    if (error) cheat_count = 0;
    pthread_mutex_unlock(&cheat_lock);
    return error;
}

int innocence_cheats_count(void) { return cheat_count; } /* Menu thread owns the list and reloads it. */

InnocenceCheat innocence_cheat_info(int index) { return cheat_groups[index].info; }

void innocence_cheat_enable(int index, int enabled) {
    pthread_mutex_lock(&cheat_lock);
    CheatGroup *group = &cheat_groups[index];
    group->info.enabled = enabled && !group->info.error;
    pthread_mutex_unlock(&cheat_lock);
}

static void innocence_cheats_frame(void) {
    pthread_mutex_lock(&cheat_lock);
    for (int i = 0; i < cheat_count; i++) {
        const CheatGroup *group = &cheat_groups[i];
        if (!group->info.enabled) continue;
        for (unsigned j = 0; j < group->count; j++) {
            CheatWrite write = group->writes[j];
            for (unsigned k = 0; k < write.repeats; k++) {
                uint32_t address = write.address + k * write.address_step;
                uint32_t value = write.value + k * write.value_step;
                if (write.width == 1) WR8(address, (uint8_t)value);
                else if (write.width == 2) WR16(address, (uint16_t)value);
                else WR32(address, value);
            }
        }
    }
    pthread_mutex_unlock(&cheat_lock);
}
