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
change and every 30 s. A relay without a name takes the board's hostname:
`<hostname>Relay1`, `<hostname>Relay2`, ..., with only the hostname's letters
and digits (`espos-e3b8` gives `espose3b8Relay1`). If those letters and digits
do not start with a letter, the name falls back to the device ID, the last
four hex digits of the MAC address: `2nd-board` on device `e3b8` gives `relaye3b81`. Boards named
after their hostname never publish the same path, as long as the hostnames
differ in their first 18 letters and digits (`relay-port` and `relayport` do
not); boards on the ID fallback differ unless their IDs match. Name the relays
to get short, stable paths that a hostname change does not move.

Upgrading from 0.1.x: unnamed relays used to be `relay1`, `relay2`, ... and
now take the hostname, so automations on the old paths stop reaching them.
To keep the old paths, give every unnamed relay its old name in **Relay
names** and leave the names you set as they are: with nothing set that is
`relay1,relay2,relay3,relay4` (as many as there are relays), and with
`pump` set only for the first one it is `pump,relay2,relay3,relay4`.

## Settings

In the device's web UI, Config, **Relays**:

| Setting | Default | Meaning |
|---|---|---|
| Relay GPIOs | `32,33,25,26` | One GPIO per relay, up to 8. The default is the LC-Relay-ESP32-4R-A2, K1 to K4. |
| Relay names | (empty) | Comma separated, in GPIO order; each names its Signal K path. Unnamed relays take the hostname (see above). |
| Relays switch on a low level | off | On when a relay energizes on a low GPIO level, off when it energizes on a high level. |
| Interlocked pairs | (empty) | e.g. `1-2,3-4`. Switching one relay of a pair on switches its partner off first. |
| Reversal pause | 500 ms | How long both relays of a pair stay off before the other one closes. |
| Pair maximum on time | 90 s | A paired relay switches off after this long; 0 for never. |

Every relay setting applies after a restart, and the web UI offers one when
a setting changes. A setting the firmware cannot use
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

The board has no USB port: the first flash needs a 3.3 V USB-serial adapter
on the programming header, and every update after that goes over WiFi.
[docs/flashing.md](docs/flashing.md) walks through it step by step.

## Build

```sh
git clone --recurse-submodules https://github.com/dirkwa/espos-relay-board
cd espos-relay-board && . <IDF in .idf-version>/export.sh
scripts/build.sh -B build-esp32 -DSDKCONFIG=build-esp32/sdkconfig -DIDF_TARGET=esp32 build
cc -I main test/test_relay_cfg.c main/relay_cfg.c -o /tmp/t && /tmp/t   # settings parser
```

## Licence

Apache-2.0.
