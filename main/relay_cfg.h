// SPDX-License-Identifier: Apache-2.0
//
// The relay settings as text (pins, names, pairs) to a table. Plain C with no
// IDF headers, so test/ can run it on the host.
#pragma once

#include <stdbool.h>
#include <stddef.h>

#define RELAY_MAX      8
#define RELAY_NAME_MAX 24

typedef struct {
    int n;
    int pin[RELAY_MAX];
    char name[RELAY_MAX][RELAY_NAME_MAX + 1];
    int partner[RELAY_MAX]; /* index of the interlocked relay, or -1 */
} relay_cfg_t;

/* pin_ok says whether the chip can drive a GPIO; NULL accepts any. On
 * failure the table is left empty and err names the first problem. */
bool relay_cfg_parse(relay_cfg_t *cfg, const char *pins, const char *names, const char *pairs,
                     bool (*pin_ok)(int pin), char *err, size_t err_len);
