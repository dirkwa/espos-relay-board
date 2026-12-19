// SPDX-License-Identifier: Apache-2.0
//
// Relay board: every relay is a Signal K switch, electrical.switches.<name>.state,
// switched by PUT. Relays may be paired (up/down of a blind, the two
// directions of a DC motor): a pair is never on together, switching one on
// releases its partner and waits a reversal pause first, and a paired relay
// may release itself after a maximum on time.
//
// Every pin change happens on the one control task, in set_relay(), so no
// ordering of PUTs, REST calls and timeouts can close both relays of a pair.
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "driver/gpio.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "espos.h"
#include "espos_cfg_keys.h"
#include "espos_config.h"
#include "espos_event.h"
#include "espos_httpd.h"
#include "espos_sk.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "relay_cfg.h"

#define REPUBLISH_MS 30000
#define PATH_MAX_LEN 64

static const char *TAG = "relays";

typedef struct {
    atomic_bool on;       /* written by the control task, read by the REST handler */
    int64_t off_at_us;    /* 0 = no maximum on time running */
    int64_t released_us;  /* when it last switched off, for its partner's pause */
    int64_t pending_us;   /* 0, or when a switch-on waiting out the pause goes ahead */
    char path[PATH_MAX_LEN];
} relay_t;

typedef struct {
    int relay;  /* -1: republish everything */
    bool on;
} cmd_t;

static relay_cfg_t s_cfg;
static relay_t s_r[RELAY_MAX];
static char s_cfg_err[96];
static QueueHandle_t s_q;
static bool s_active_low;
static int32_t s_dead_ms = 500, s_max_run_s = 90;

static void publish(int i)
{
    espos_sk_publish_bool(s_r[i].path, atomic_load(&s_r[i].on));
}

static void drive(int i, bool on)
{
    gpio_set_level(s_cfg.pin[i], on != s_active_low);
    if (atomic_load(&s_r[i].on) && !on) s_r[i].released_us = esp_timer_get_time();
    atomic_store(&s_r[i].on, on);
}

static void switch_on(int i)
{
    int p = s_cfg.partner[i];
    if (!atomic_load(&s_r[i].on)) ESP_LOGI(TAG, "%s on", s_cfg.name[i]);
    drive(i, true);
    // Each on restarts the clock, so a switch held on by repeated PUTs stays on.
    s_r[i].off_at_us = (p >= 0 && s_max_run_s > 0) ? esp_timer_get_time() + (int64_t)s_max_run_s * 1000000 : 0;
}

// The only way a relay is switched on (directly or, after a reversal pause,
// by control_task), and it always opens the partner first: the interlock
// lives here and nowhere else.
static void set_relay(int i, bool on)
{
    int p = s_cfg.partner[i];
    s_r[i].pending_us = 0;
    if (!on) {
        if (atomic_load(&s_r[i].on)) ESP_LOGI(TAG, "%s off", s_cfg.name[i]);
        drive(i, false);
        s_r[i].off_at_us = 0;
        return;
    }
    if (p >= 0) {
        // The newest command wins: a partner still waiting out its own pause
        // must never switch on after this one.
        s_r[p].pending_us = 0;
        if (atomic_load(&s_r[p].on)) {
            set_relay(p, false);
            publish(p); /* the partner's stop shows before the pause, not after it */
        }
        // A motor still turning when its polarity flips sends a current spike
        // through the contacts; let it stop first. The control task switches
        // this relay on when the pause is over, and keeps serving commands
        // and maximum on times meanwhile.
        int64_t until = s_r[p].released_us ? s_r[p].released_us + (int64_t)s_dead_ms * 1000 : 0;
        if (until > esp_timer_get_time()) {
            s_r[i].pending_us = until;
            return;
        }
    }
    switch_on(i);
}

static void control_task(void *arg)
{
    (void)arg;
    int64_t next_publish = 0;
    for (;;) {
        int64_t now = esp_timer_get_time();
        int64_t wake = next_publish > now ? next_publish : now;
        for (int i = 0; i < s_cfg.n; i++) {
            if (s_r[i].off_at_us && s_r[i].off_at_us < wake) wake = s_r[i].off_at_us;
            if (s_r[i].pending_us && s_r[i].pending_us < wake) wake = s_r[i].pending_us;
        }
        TickType_t ticks = wake > now ? pdMS_TO_TICKS((wake - now) / 1000 + 1) : 0;
        cmd_t c;
        if (xQueueReceive(s_q, &c, ticks) == pdTRUE) {
            if (c.relay < 0) {
                next_publish = 0;
            } else {
                set_relay(c.relay, c.on);
                publish(c.relay);
            }
        }
        now = esp_timer_get_time();
        for (int i = 0; i < s_cfg.n; i++) {
            if (s_r[i].pending_us && now >= s_r[i].pending_us) {
                // A tick-rounded wait can wake a tick early: set_relay
                // checks the pause again and stays pending if it is not over.
                set_relay(i, true);
                if (!s_r[i].pending_us) publish(i);
            }
            if (s_r[i].off_at_us && now >= s_r[i].off_at_us) {
                ESP_LOGW(TAG, "%s: maximum on time reached", s_cfg.name[i]);
                set_relay(i, false);
                publish(i);
            }
        }
        if (now >= next_publish) {
            // A fresh timestamp, and a restarted server learns the paths again:
            // it routes a PUT only to a source that has published the path.
            for (int i = 0; i < s_cfg.n; i++) publish(i);
            next_publish = now + (int64_t)REPUBLISH_MS * 1000;
        }
    }
}

static bool post(int relay, bool on)
{
    cmd_t c = { .relay = relay, .on = on };
    return xQueueSend(s_q, &c, 0) == pdTRUE;
}

// On the stream task: parse, queue, return. The relay switches on the
// control task, after a reversal pause if one is due.
static esp_err_t on_put(const char *path, const char *value_json, void *arg)
{
    (void)path;
    bool on;
    if (strcmp(value_json, "true") == 0 || strcmp(value_json, "1") == 0) {
        on = true;
    } else if (strcmp(value_json, "false") == 0 || strcmp(value_json, "0") == 0) {
        on = false;
    } else {
        return ESP_ERR_INVALID_ARG;
    }
    return post((int)(intptr_t)arg, on) ? ESP_OK : ESP_FAIL;
}

static void on_stream_connected(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg, (void)base, (void)id, (void)data;
    post(-1, false);
}

// The settings error travels with the (then empty) list, so the page or
// curl that finds no relays also learns which setting to fix.
static esp_err_t relays_get(httpd_req_t *req)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *list = cJSON_AddArrayToObject(root, "relays");
    if (s_cfg_err[0]) cJSON_AddStringToObject(root, "error", s_cfg_err);
    for (int i = 0; i < s_cfg.n; i++) {
        cJSON *r = cJSON_CreateObject();
        cJSON_AddNumberToObject(r, "relay", i + 1);
        cJSON_AddStringToObject(r, "name", s_cfg.name[i]);
        cJSON_AddNumberToObject(r, "gpio", s_cfg.pin[i]);
        cJSON_AddStringToObject(r, "path", s_r[i].path);
        cJSON_AddBoolToObject(r, "on", atomic_load(&s_r[i].on));
        if (s_cfg.partner[i] >= 0) cJSON_AddNumberToObject(r, "pairedWith", s_cfg.partner[i] + 1);
        cJSON_AddItemToArray(list, r);
    }
    char *json = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!json) return espos_httpd_send_error(req, "500 Internal Server Error", "nomem", "out of memory");
    esp_err_t err = espos_httpd_send_json(req, NULL, json);
    cJSON_free(json);
    return err;
}

// POST /api/v1/app/relays {"relay": 1 | "<name>", "on": true}: switching
// without a Signal K server, from curl or a page of the device's own.
static esp_err_t relays_post(httpd_req_t *req)
{
    if (!espos_httpd_require_json(req)) return ESP_OK;
    char *body = NULL;
    size_t len = 0;
    if (espos_httpd_read_body(req, &body, &len) != ESP_OK) return ESP_FAIL;
    cJSON *root = cJSON_ParseWithLength(body, len);
    free(body);
    const cJSON *rel = cJSON_GetObjectItemCaseSensitive(root, "relay");
    const cJSON *on = cJSON_GetObjectItemCaseSensitive(root, "on");
    int idx = -1;
    if (cJSON_IsNumber(rel)) {
        // Range first: casting a double outside int's range is undefined.
        double v = rel->valuedouble;
        if (v >= 1 && v <= s_cfg.n && v == (int)v) idx = (int)v - 1;
    } else if (cJSON_IsString(rel)) {
        for (int i = 0; i < s_cfg.n; i++) {
            if (strcmp(rel->valuestring, s_cfg.name[i]) == 0) idx = i;
        }
    }
    bool valid = idx >= 0 && cJSON_IsBool(on);
    bool want = cJSON_IsTrue(on);
    cJSON_Delete(root);
    if (!valid) {
        return espos_httpd_send_error(req, "400 Bad Request", "bad_request",
                                      "expected {\"relay\": <number or name>, \"on\": true|false}");
    }
    if (!post(idx, want)) return espos_httpd_send_error(req, "503 Service Unavailable", "busy", "command queue full");
    return espos_httpd_send_json(req, "202 Accepted", "{\"status\":\"queued\"}");
}

static bool pin_ok(int pin)
{
    if (pin < 0 || pin >= GPIO_NUM_MAX || !GPIO_IS_VALID_OUTPUT_GPIO(pin)) return false;
#if CONFIG_IDF_TARGET_ESP32
    if (pin >= 6 && pin <= 11) return false; /* the SPI flash */
#endif
    return true;
}

static void load_config(void)
{
    char pins[49] = "", names[201] = "", pairs[33] = "";
    espos_config_get_str(ESPOS_CFG_NS_RELAYS, ESPOS_CFG_RELAYS_PINS, pins, sizeof(pins), NULL);
    espos_config_get_str(ESPOS_CFG_NS_RELAYS, ESPOS_CFG_RELAYS_NAMES, names, sizeof(names), NULL);
    espos_config_get_str(ESPOS_CFG_NS_RELAYS, ESPOS_CFG_RELAYS_PAIRS, pairs, sizeof(pairs), NULL);
    espos_config_get_bool(ESPOS_CFG_NS_RELAYS, ESPOS_CFG_RELAYS_ACTIVE_LOW, &s_active_low);
    espos_config_get_i32(ESPOS_CFG_NS_RELAYS, ESPOS_CFG_RELAYS_PAIR_DEAD_MS, &s_dead_ms);
    espos_config_get_i32(ESPOS_CFG_NS_RELAYS, ESPOS_CFG_RELAYS_PAIR_MAX_RUN_S, &s_max_run_s);
    // Unnamed relays take the board's name, so two boards on one server do
    // not publish the same paths. The network is not up yet, so the id and
    // the default hostname are worked out the way espos_net does.
    char id[5] = "0000", host[33] = "";
    uint8_t mac[6];
    if (esp_read_mac(mac, ESP_MAC_BASE) == ESP_OK) snprintf(id, sizeof(id), "%02x%02x", mac[4], mac[5]);
    espos_config_get_str(ESPOS_CFG_NS_NET, ESPOS_CFG_NET_HOSTNAME, host, sizeof(host), NULL);
    if (!host[0]) snprintf(host, sizeof(host), "espos-%s", id);
    // A bad setting leaves every relay unconfigured rather than guessing: the
    // device stays online, and GET /api/v1/app/relays says what to fix.
    if (!relay_cfg_parse(&s_cfg, pins, names, pairs, host, id, pin_ok, s_cfg_err, sizeof(s_cfg_err))) {
        ESP_LOGE(TAG, "relay settings refused, no relay is switched: %s", s_cfg_err);
        // Names or pairs may be what is wrong while the GPIOs are fine: then
        // the relays are still held off rather than left to float.
        relay_cfg_t pins_only;
        if (relay_cfg_parse(&pins_only, pins, NULL, NULL, NULL, NULL, pin_ok, NULL, 0)) {
            for (int i = 0; i < pins_only.n; i++) {
                gpio_set_level(pins_only.pin[i], s_active_low);
                gpio_config_t out = { .pin_bit_mask = 1ULL << pins_only.pin[i], .mode = GPIO_MODE_OUTPUT };
                gpio_config(&out);
            }
        }
    }
}

void app_main(void)
{
    // Without the queue and its consumer no command can work: stop at boot,
    // relays never driven, rather than accept commands nothing carries out.
    s_q = xQueueCreate(16, sizeof(cmd_t));
    ESP_ERROR_CHECK(s_q ? ESP_OK : ESP_ERR_NO_MEM);
    // Relays to a known off before the network: espos_start_network() can
    // take seconds, and a floating input may read as on to the driver.
    ESP_ERROR_CHECK(espos_init());
    load_config();
    for (int i = 0; i < s_cfg.n; i++) {
        snprintf(s_r[i].path, sizeof(s_r[i].path), "electrical.switches.%s.state", s_cfg.name[i]);
        // Level first, then direction, so the pin never shows "on" for a moment.
        gpio_set_level(s_cfg.pin[i], s_active_low);
        gpio_config_t out = { .pin_bit_mask = 1ULL << s_cfg.pin[i], .mode = GPIO_MODE_OUTPUT };
        ESP_ERROR_CHECK(gpio_config(&out));
        drive(i, false);
        if (s_cfg.partner[i] > i) {
            ESP_LOGI(TAG, "%s (GPIO %d) and %s (GPIO %d) interlocked", s_cfg.name[i], s_cfg.pin[i],
                     s_cfg.name[s_cfg.partner[i]], s_cfg.pin[s_cfg.partner[i]]);
        } else if (s_cfg.partner[i] < 0) {
            ESP_LOGI(TAG, "%s on GPIO %d", s_cfg.name[i], s_cfg.pin[i]);
        }
    }
    ESP_ERROR_CHECK(xTaskCreate(control_task, "relays", 3072, NULL, 5, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);

    ESP_ERROR_CHECK(espos_start_network());
    for (int i = 0; i < s_cfg.n; i++) {
        ESP_ERROR_CHECK(espos_sk_put_handler_register(s_r[i].path, on_put, (void *)(intptr_t)i));
    }
    ESP_ERROR_CHECK(esp_event_handler_register(ESPOS_EVENT, ESPOS_EVENT_SK_STREAM_CONNECTED, on_stream_connected, NULL));
    static const httpd_uri_t uris[] = {
        { .uri = "/api/v1/app/relays", .method = HTTP_GET, .handler = relays_get },
        { .uri = "/api/v1/app/relays", .method = HTTP_POST, .handler = relays_post },
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) ESP_ERROR_CHECK(espos_httpd_register(&uris[i]));
}
