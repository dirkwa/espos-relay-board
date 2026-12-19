# espos-relay-board

Firmware for ESP32 relay boards: every relay becomes a Signal K switch you can
switch from any Signal K app, a rule engine or a button. Relays can be paired
for loads that run in two directions, such as blinds, awnings or a DC motor,
and a pair is never on together. Built on [espOS](https://github.com/signalk-espOS/espOS):
WiFi setup, the web UI, Signal K pairing and signed updates over the air come
with it.

| Board | Chip | Status |
|---|---|---|
| LC-Relay-ESP32-4R-A2 (4 relays, 7-30 V DC or 230 V AC supply) | ESP32-WROOM-32E, 4 MB | builds; not yet tested on the board |

Any ESP32 board with relays on GPIOs works: the pins are a setting.

## Signal K

Relay `n` is `electrical.switches.<name>.state`, a boolean. A PUT of `true`
switches it on, `false` off; the device publishes the real state after every
change and every 30 s. Names default to `relay1`, `relay2`, ...

## Settings

In the device's web UI, Config, **Relays**:

| Setting | Default | Meaning |
|---|---|---|
| Relay GPIOs | `32,33,25,26` | One GPIO per relay, up to 8. The default is the LC-Relay-ESP32-4R-A2, K1 to K4. |
| Relay names | (empty) | Comma separated, in GPIO order; each names its Signal K path. |
| Relays switch on a low level | off | On when a relay energizes on a low GPIO level, off when it energizes on a high level. |
| Interlocked pairs | (empty) | e.g. `1-2,3-4`. Switching one relay of a pair on switches its partner off first. |
| Reversal pause | 500 ms | How long both relays of a pair stay off before the other one closes. |
| Pair maximum on time | 90 s | A paired relay switches off after this long; 0 for never. |

GPIOs, names and pairs apply after a restart. A setting the firmware cannot use
switches nothing, and `GET /api/v1/app/relays` says why. With bad names or
pairs the relays are held off; with a bad GPIO list (a flash pin, a GPIO
twice) the firmware drives no pin at all. An undriven relay, then or before
boot, depends on the board: its driver input needs a resistor that holds it
off.

### Example: two groups of blinds

DC blind motors with two wires change direction with polarity. Two changeover
relays per group make an H-bridge (NO to +V, NC to 0 V, COM to a motor lead).
With

- Relay names `blinds1Up,blinds1Down,blinds2Up,blinds2Down`
- Interlocked pairs `1-2,3-4`

`electrical.switches.blinds1Up.state` = `true` raises group 1, `false` stops
it, and a PUT to `blinds1Down` while it rises stops it, waits the reversal
pause and lowers it.

## Without a Signal K server

The REST API takes the web UI's login or, once `httpd.api_key` is set, the
device's API key (espOS `docs/rest-api.md`):

```sh
curl -H "Authorization: Bearer $KEY" http://<device>/api/v1/app/relays
curl -X POST http://<device>/api/v1/app/relays -H "Authorization: Bearer $KEY" \
     -H 'Content-Type: application/json' -d '{"relay": "blinds1Up", "on": true}'   # or "relay": 1
```

## Flashing the LC-Relay-ESP32-4R-A2

The board has no USB port. Use a USB-serial adapter set to 3.3 V logic on the
programming header: GND to GND, TX to RX, RX to TX, and power from the
adapter's 5 V or the 7-30 V terminal (never from 230 V while flashing).
Bridge IO0 to GND and reset to enter the download mode, flash
`relay-board-esp32-<version>-merged.bin` at offset `0x0`, remove the bridge
and reset. The device then opens the espOS setup WiFi. Later updates come over
the air.

## Build

```sh
git clone --recurse-submodules https://github.com/dirkwa/espos-relay-board
cd espos-relay-board && . <IDF in .idf-version>/export.sh
scripts/build.sh -B build-esp32 -DSDKCONFIG=build-esp32/sdkconfig -DIDF_TARGET=esp32 build
cc -I main test/test_relay_cfg.c main/relay_cfg.c -o /tmp/t && /tmp/t   # settings parser
```

## Licence

Apache-2.0.
