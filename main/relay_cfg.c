// SPDX-License-Identifier: Apache-2.0
#include "relay_cfg.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static bool fail(relay_cfg_t *cfg, char *err, size_t err_len, const char *fmt, ...)
{
    cfg->n = 0;
    if (err && err_len) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(err, err_len, fmt, ap);
        va_end(ap);
    }
    return false;
}

/* Next comma-separated field of *s into out; false at the end of the list. */
static bool next_field(const char **s, char *out, size_t out_len, bool *too_long)
{
    if (!*s) return false;
    const char *end = strchr(*s, ',');
    size_t len = end ? (size_t)(end - *s) : strlen(*s);
    // Truncated rather than left unfilled, so an error message can quote it.
    *too_long = len >= out_len;
    size_t copy = *too_long ? out_len - 1 : len;
    memcpy(out, *s, copy);
    out[copy] = '\0';
    *s = end ? end + 1 : NULL;
    return true;
}

static bool parse_int(const char *s, int *out)
{
    if (!*s) return false;
    int v = 0;
    for (; *s; s++) {
        if (!isdigit((unsigned char)*s) || v > 99) return false;
        v = v * 10 + (*s - '0');
    }
    *out = v;
    return true;
}

static bool name_ok(const char *s)
{
    if (!isalpha((unsigned char)s[0])) return false;
    for (; *s; s++) {
        if (!isalnum((unsigned char)*s)) return false;
    }
    return true;
}

#define HOST_PREFIX_MAX 18 /* leaves room for "Relay8" in RELAY_NAME_MAX */

/* Letters and digits of s, at most max of them. */
static void alnum_only(char *out, size_t max, const char *s)
{
    size_t n = 0;
    for (; s && *s && n < max; s++) {
        if (isalnum((unsigned char)*s)) out[n++] = *s;
    }
    out[n] = '\0';
}

void relay_default_name(char out[RELAY_NAME_MAX + 1], const char *host, const char *id, int n)
{
    char prefix[HOST_PREFIX_MAX + 1];
    alnum_only(prefix, HOST_PREFIX_MAX, host);
    if (isalpha((unsigned char)prefix[0])) {
        snprintf(out, RELAY_NAME_MAX + 1, "%sRelay%d", prefix, n);
        return;
    }
    char tag[9];
    alnum_only(tag, sizeof(tag) - 1, id);
    snprintf(out, RELAY_NAME_MAX + 1, "relay%s%d", tag, n);
}

bool relay_cfg_parse(relay_cfg_t *cfg, const char *pins, const char *names, const char *pairs, const char *host,
                     const char *id, bool (*pin_ok)(int pin), char *err, size_t err_len)
{
    memset(cfg, 0, sizeof(*cfg));
    for (int i = 0; i < RELAY_MAX; i++) cfg->partner[i] = -1;
    if (err && err_len) err[0] = '\0';

    char f[RELAY_NAME_MAX + 1];
    bool too_long;
    const char *s = pins;
    int n = 0;
    while (s && *s ? next_field(&s, f, sizeof(f), &too_long) : false) {
        int pin;
        if (n == RELAY_MAX) return fail(cfg, err, err_len, "more than %d relays", RELAY_MAX);
        if (too_long || !parse_int(f, &pin)) return fail(cfg, err, err_len, "relay %d: \"%s\" is not a GPIO", n + 1, f);
        if (pin_ok && !pin_ok(pin)) return fail(cfg, err, err_len, "relay %d: GPIO %d cannot drive a relay", n + 1, pin);
        for (int j = 0; j < n; j++) {
            if (cfg->pin[j] == pin) return fail(cfg, err, err_len, "relays %d and %d both use GPIO %d", j + 1, n + 1, pin);
        }
        cfg->pin[n++] = pin;
    }
    if (n == 0) return fail(cfg, err, err_len, "no relay GPIOs");

    s = names;
    int k = 0;
    while (s && *s ? next_field(&s, f, sizeof(f), &too_long) : false) {
        if (k == n) return fail(cfg, err, err_len, "more names than relays");
        if (too_long || !name_ok(f)) return fail(cfg, err, err_len, "relay %d: \"%s\" is not a usable name", k + 1, f);
        strcpy(cfg->name[k++], f);
    }
    for (int i = 0; i < n; i++) {
        if (!cfg->name[i][0]) relay_default_name(cfg->name[i], host, id, i + 1);
        for (int j = 0; j < i; j++) {
            if (strcmp(cfg->name[i], cfg->name[j]) == 0) {
                return fail(cfg, err, err_len, "relays %d and %d are both named %s", j + 1, i + 1, cfg->name[i]);
            }
        }
    }

    s = pairs;
    while (s && *s ? next_field(&s, f, sizeof(f), &too_long) : false) {
        int a, b;
        char *dash = too_long ? NULL : strchr(f, '-');
        if (!dash) return fail(cfg, err, err_len, "pair \"%s\" is not <relay>-<relay>", f);
        *dash = '\0';
        if (!parse_int(f, &a) || !parse_int(dash + 1, &b)) return fail(cfg, err, err_len, "pair \"%s-%s\" is not <relay>-<relay>", f, dash + 1);
        if (a < 1 || a > n || b < 1 || b > n) return fail(cfg, err, err_len, "pair %d-%d names a relay that does not exist", a, b);
        if (a == b) return fail(cfg, err, err_len, "pair %d-%d pairs a relay with itself", a, b);
        if (cfg->partner[a - 1] >= 0 || cfg->partner[b - 1] >= 0) return fail(cfg, err, err_len, "pair %d-%d: a relay can be in one pair only", a, b);
        cfg->partner[a - 1] = b - 1;
        cfg->partner[b - 1] = a - 1;
    }
    cfg->n = n;
    return true;
}
