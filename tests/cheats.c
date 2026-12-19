#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint8_t data[32];
static void WR8(uint32_t address, uint8_t value) {
    data[address - 0x8116f000u] = value;
}
static void WR16(uint32_t address, uint16_t value) {
    WR8(address, (uint8_t)value);
    WR8(address + 1, (uint8_t)(value >> 8));
}
static void WR32(uint32_t address, uint32_t value) {
    WR16(address, (uint16_t)value);
    WR16(address + 2, (uint16_t)(value >> 16));
}

#include "../kit/overrides/runtime/gfx/cheats.inc"

static void test_runtime(void) {
    FILE *file = tmpfile();
    assert(file);
    fputs("\xef\xbb\xbf# PCSG00009\r\n"
          "_V1 Direct write\r\n"
          "$0000 8116F000 000000AB # comment\r\n"
          "$0100 8116F002 0000CDEF\r\n"
          "$0200 8116F004 12345678\r\n"
          "_V0 Mixed\r\n"
          "$0000 8116F009 000000FF\r\n"
          "$4001 8116F00A 000000FF\r\n"
          "_V0 Crosses end of data\r\n"
          "$0200 811841FA 12345678\r\n"
          "_V0 Code segment\r\n"
          "$0200 81000000 12345678\r\n"
          "_V0 Bad line\r\n"
          "$0200 8116F008 000X0000\r\n", file);
    rewind(file);
    assert(!cheat_read_file(file));
    fclose(file);
    assert(innocence_cheats_count() == 5);
    assert(!strcmp(innocence_cheat_info(0).name, "Direct write"));
    innocence_cheats_frame();
    assert(data[0] == 0 && !innocence_cheat_info(0).enabled);
    for (int i = 1; i < 5; i++) {
        assert(innocence_cheat_info(i).error);
        innocence_cheat_enable(i, 1);
        assert(!innocence_cheat_info(i).enabled);
    }
    innocence_cheat_enable(0, 1);
    innocence_cheats_frame();
    const uint8_t expected[] = {0xab, 0, 0xef, 0xcd, 0x78, 0x56, 0x34, 0x12, 0, 0};
    assert(!memcmp(data, expected, sizeof expected));
    innocence_cheat_enable(0, 0);
    innocence_cheats_frame();
    assert(!memcmp(data, expected, sizeof expected));
    data[0] = 0;
    innocence_cheats_frame();
    assert(data[0] == 0);
}

static void test_series(void) {
    cheat_count = 0;
    memset(data, 0, sizeof data);
    FILE *file = tmpfile();
    assert(file);
    fputs("_V0 Series\n"
          "$4001 8116F000 000000FF\n"
          "$0003 00000002 00000001\n"
          "$4101 8116F008 0000FFFE\n"
          "# Comment before the series parameters\n"
          "$0002 00000004 00000003\n"
          "$4201 8116F010 FFFF0000\n"
          "$0002 00000008 00010001\n"
          "_V0 Missing parameters\n"
          "$4001 8116F002 000000FF\n"
          "_V0 Group with a bad series\n"
          "$0000 8116F002 000000FF\n"
          "$4201 811841F4 00000001\n"
          "$0002 00000005 00000000\n"
          "_V0 Overflowing address\n"
          "$4001 8116F002 000000FF\n"
          "$0002 FFFFFFFF 00000000\n"
          "_V0 Invalid count\n"
          "$4001 8116F002 000000FF\n"
          "$0000 00000000 00000000\n"
          "_V0 Oversized series\n"
          "$4001 8116F002 000000FF\n"
          "$1001 00000000 00000000\n", file);
    rewind(file);
    assert(!cheat_read_file(file));
    fclose(file);
    assert(innocence_cheats_count() == 6);
    assert(!innocence_cheat_info(0).error);
    innocence_cheat_enable(0, 1);
    for (int i = 1; i < 6; i++) {
        assert(innocence_cheat_info(i).error);
        innocence_cheat_enable(i, 1);
        assert(!innocence_cheat_info(i).enabled);
    }
    innocence_cheats_frame();
    const uint8_t expected[32] = {
        0xff, 0, 0, 0, 1, 0, 0, 0, 0xfe, 0xff, 0, 0, 1, 0, 0, 0,
        0, 0, 0xff, 0xff, 0, 0, 0, 0, 1, 0, 0, 0,
    };
    assert(!memcmp(data, expected, sizeof expected));
    innocence_cheat_enable(0, 0);
    data[4] = 0;
    innocence_cheats_frame();
    assert(data[4] == 0);
}

int main(int argc, char **argv) {
    (void)argv;
    test_runtime();
    test_series();
    if (argc > 1) {
        /* Run from a folder holding cheats/PCSG00009.psv from the community VitaCheat table. */
        assert(!innocence_cheats_reload());
        assert(innocence_cheats_count() == 33);
        assert(!strcmp(innocence_cheat_info(0).name, "Game Speed 2x"));
        assert(innocence_cheat_info(0).error);
        assert(!strcmp(innocence_cheat_info(4).name, "One Hit-Kill [after Fight]"));
        assert(!innocence_cheat_info(4).error && !innocence_cheat_info(4).enabled);
        int compatible = 0;
        for (int i = 0; i < innocence_cheats_count(); i++) {
            InnocenceCheat info = innocence_cheat_info(i);
            assert(!info.enabled);
            if (!info.error) compatible++;
        }
        assert(compatible == 20);
        printf("%d compatible cheats.\n", compatible);
    }
    return 0;
}
