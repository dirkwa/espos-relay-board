// SPDX-License-Identifier: Apache-2.0
//
// Host test for the settings parser: cc -I main test/test_relay_cfg.c main/relay_cfg.c
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "relay_cfg.h"

static bool no_flash_pins(int pin) { return pin <= 33 && !(pin >= 6 && pin <= 11); }

static void ok(const char *pins, const char *names, const char *pairs, relay_cfg_t *c)
{
    char err[96];
    if (!relay_cfg_parse(c, pins, names, pairs, no_flash_pins, err, sizeof(err))) {
        fprintf(stderr, "unexpected failure for '%s' '%s' '%s': %s\n", pins, names, pairs, err);
        assert(0);
    }
}

static void bad(const char *pins, const char *names, const char *pairs, const char *want)
{
    relay_cfg_t c;
    char err[96];
    assert(!relay_cfg_parse(&c, pins, names, pairs, no_flash_pins, err, sizeof(err)));
    assert(c.n == 0);
    if (!strstr(err, want)) {
        fprintf(stderr, "'%s' '%s' '%s': error \"%s\" lacks \"%s\"\n", pins, names, pairs, err, want);
        assert(0);
    }
}

int main(void)
{
    relay_cfg_t c;
    ok("32,33,25,26", "", "", &c);
    assert(c.n == 4 && c.pin[3] == 26 && strcmp(c.name[0], "relay1") == 0 && c.partner[0] == -1);

    ok("32,33,25,26", "blinds1Up,blinds1Down", "1-2,3-4", &c);
    assert(strcmp(c.name[1], "blinds1Down") == 0 && strcmp(c.name[2], "relay3") == 0);
    assert(c.partner[0] == 1 && c.partner[1] == 0 && c.partner[2] == 3 && c.partner[3] == 2);

    ok("4", NULL, NULL, &c);
    assert(c.n == 1);
    ok("32,33,25,26,27,4,2,3", "", "", &c);
    assert(c.n == 8);
    ok("32,33,", "", "", &c);
    assert(c.n == 2);

    bad("", "", "", "no relay");
    bad("32,7", "", "", "GPIO 7");
    bad("32,32", "", "", "both use GPIO 32");
    bad("32,x", "", "", "not a GPIO");
    bad("1,2,3,4,5,12,13,14,15", "", "", "more than 8");
    bad("32,33", "a,b,c", "", "more names");
    bad("32,33", "up,up", "", "both named up");
    ok("32", "abcdefghijklmnopqrstuvwx", "", &c);
    assert(strcmp(c.name[0], "abcdefghijklmnopqrstuvwx") == 0 && c.partner[0] == -1);
    bad("32", "abcdefghijklmnopqrstuvwxy", "", "not a usable name");
    bad("0000000000000000000000005", "", "", "not a GPIO"); /* 24 zeros alone would read as GPIO 0 */
    bad("32,33", "", "1-00000000000000000000002", "not <relay>-<relay>");
    bad("32,33", "9lives", "", "not a usable name");
    bad("32,33", "", "1-3", "does not exist");
    bad("32,33", "", "1-1", "itself");
    bad("32,33,25", "", "1-2,2-3", "one pair only");
    bad("32,33", "", "12", "not <relay>-<relay>");
    puts("relay_cfg: all passed");
    return 0;
}
