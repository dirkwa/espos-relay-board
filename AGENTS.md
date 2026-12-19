# espos-relay-board

Relay board firmware on espOS. Every relay is a Signal K switch
(`electrical.switches.<name>.state`, switched by PUT); relays can be paired
(the two directions of a blind or DC motor), and a pair is never on
together. Pins, names and pairs are settings, so one image serves any board
with relays on GPIOs. The reference board is the LC-Relay-ESP32-4R-A2
(classic ESP32, 4 MB). Wi-Fi, config, the web UI, Signal K and OTA are espOS
(the `espos/` submodule).

## Rules

- **Fixes to WiFi, config, OTA, Signal K or the web UI belong in espOS**,
  with a host test where the logic is testable. Merge there first, then bump
  the submodule here. A workaround here names the espOS issue and goes when
  the bump lands.
- **The interlock lives in one place.** Only `set_relay()` on the control
  task switches a relay on, and it opens the partner first. PUT handlers,
  REST handlers and timers queue commands; none touches a pin.
- **Relays are off after a reset.** Nothing restores an earlier state
  without a setting that says so.
- **The settings parser stays plain C** (`main/relay_cfg.c`) with its host
  test in `test/`; extend the test with the parser.
- **Partition tables are fixed at the first USB flash.** OTA never rewrites
  them, so a change reaches only newly flashed boards.
- **Build through `scripts/build.sh`** (espOS's locked, nice'd wrapper), one
  build directory per target. Zero warnings in this repo's code and in espOS.
  CI builds with `idf.py` in Espressif's container, and its gate lets through
  only warnings that are not ours to fix: registry components under
  `managed_components/`, IDF's own esp_wifi/wpa_supplicant include check, the
  development signing key and the component manager's re-run notice.
- **Never commit boat configuration** (WiFi credentials, server addresses) or
  the signing key. Site config lives in NVS.

## Conventions

- Angular conventional commits and PR titles, `type(scope): subject`, subject
  lower case, at most 50 characters. PR titles become the release notes
  (release-please, `.github/release.yml`, labels from `label-by-title.yml`).
  Mark a breaking change with `!` in the PR title.
- Branch names `feat/…`, `fix/…`, `docs/…`; never commit to `main`.
- No AI attribution anywhere: no Co-Authored-By, no "Generated with".
- No version bumps or tags by hand; release-please cuts releases.
- Squash-merge every PR, the release PR included.
- Comments say why, not what.
