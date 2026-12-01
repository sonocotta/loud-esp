# Legacy ESPHome configs

The configs that the modular ones in `../loud-esp/`, `../loud-esp-mini/` and
`../loud-esp-rfid-edition/` replaced. They are kept as reference - for the
display layout, the IR code mapping and the pin guesses in their commented-out
blocks - and are **not** validated or built by CI.

They do not compile against current ESPHome without edits: among other things
`ota:` is now a list of platforms, and they use the older
`esphome_wifi_ssid` / `esphome_wifi_password` / `esphome_ota_password` secret
names rather than the `wifi_ssid` / `wifi_password` / `ota_password` of
`../secrets.yaml.example`.

| File | What it was |
|---|---|
| `loud-esp.yaml` | Full-size board: `i2s_audio` media player, ILI9341 + XPT2046, Samsung IR volume handling |
| `loud-esp-mini.yaml` | Mini board: `i2s_audio` media player with LED playback feedback |
| `loud-esp-mopidy-monitor.yaml` | A standalone project rather than a board config: a Mopidy now-playing monitor drawn on the TFT. Nothing in `../packages/` replaces it |
| `loud-esp-rfid.yaml` | Where the RFID edition work started: RC522, the hand-rolled ambient light effects, snapclient, and commented-out blocks for the battery, rotary encoder, I2C expander and per-tag binary sensors |

See [../README.md](../README.md) for what replaced them.
