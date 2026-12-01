# ESPHome Firmware for Loud-ESP

ESPHome configurations for the three Loud-ESP boards. Each board gets a
network audio player that Home Assistant adopts as a device and Music
Assistant drives as a speaker, plus whatever else the board carries -
RGB LED, IR receiver, TFT, RFID reader.

- [Layout](#layout)
- [Quick start](#quick-start)
- [Boards and configs](#boards-and-configs)
- [Players: Sendspin and Snapcast](#players-sendspin-and-snapcast)
- [Feature toggles](#feature-toggles)
- [Packages](#packages)
- [RFID tags](#rfid-tags)
- [Secrets](#secrets)
- [VS Code tasks](#vs-code-tasks)
- [Validation and CI](#validation-and-ci)
- [Pin reference](#pin-reference)
- [Legacy configs](#legacy-configs)

## Layout

```
firmware/esphome/
├── packages/                   shared building blocks (not valid on their own)
├── loud-esp/                   full-size board
├── loud-esp-mini/              mini board
├── loud-esp-rfid-edition/      RFID edition
├── legacy/                     superseded configs, kept for reference
├── secrets.yaml.example        template for secrets.yaml
├── requirements.txt            pinned ESPHome version
├── validate-all.sh             validates every board config
└── .vscode/tasks.json          build/upload/validate tasks
```

A board config is a thin file: board-specific pins and feature toggles in
`substitutions:`, then a `packages:` block that pulls the functionality in
from `../packages`. Everything that is not specific to one board lives in a
package and is shared.

## Quick start

```bash
cd firmware/esphome

# 1. Toolchain (once per clone)
python3 -m venv .venv
.venv/bin/pip install -r requirements.txt

# 2. Credentials
cp secrets.yaml.example secrets.yaml
$EDITOR secrets.yaml

# 3. Check everything still validates
./validate-all.sh

# 4. Build and flash one board over USB
.venv/bin/esphome run loud-esp-rfid-edition/loud-esp-rfid-sendspin.yaml \
  --device /dev/cu.usbserial-0001
```

In VS Code, use the tasks instead - see [VS Code tasks](#vs-code-tasks).

The first build downloads the ESP-IDF toolchain (a few hundred MB) and takes
several minutes; later builds take about a minute. After the first USB flash,
every further update can go over the air with `--device OTA`.

**With more than one board connected**, always pass `--device` explicitly (or
use the "(pick port)" task). `esphome run` with no device argument will happily
pick the wrong board.

## Boards and configs

| Config | Board | Player | What it drives |
|---|---|---|---|
| `loud-esp/loud-esp-sendspin.yaml` | Loud-ESP, full size | Sendspin | I2S audio, RGB LED, IR receiver, ILI9341 TFT; XPT2046 touch and battery sense available via toggles |
| `loud-esp-mini/loud-esp-mini-sendspin.yaml` | Loud-ESP Mini | Sendspin | I2S audio, RGB LED; battery sense via toggle |
| `loud-esp-rfid-edition/loud-esp-rfid-sendspin.yaml` | Loud-ESP RFID Edition | Sendspin | I2S audio, speaker power switch, 12-LED RGB bar with ambient effects, IR receiver, RC522 RFID reader; rotary encoder, battery and charger sense available via toggles |
| `loud-esp-rfid-edition/loud-esp-rfid-snapclient.yaml` | Loud-ESP RFID Edition | Snapcast client | Same hardware, joined to a Snapcast server instead |

All four are built on the classic ESP32 (WROVER module: 16 MB flash, PSRAM),
with the ESP-IDF framework. Current sizes: about 1.3 MB of flash and 30% of
internal RAM, so there is plenty of room to add to them.

## Players: Sendspin and Snapcast

**Sendspin** is the default. It is a built-in ESPHome component (2026.10+) that
makes the board a synchronized player for Music Assistant, with the usual
ESPHome `media_player` entity on top - so Home Assistant can also use it for
TTS announcements, which duck the music and restore the volume afterwards. It
needs no external components and no server configuration beyond having Music
Assistant on the network.

Pairing is dynamic: the "Sendspin Pairing Code" sensor shows the six-digit code
when Music Assistant asks for one. Unpaired (guest) access stays available, so
pairing is optional.

**Snapcast** is the alternative, for an existing Snapcast setup. It uses the
third-party [esphome-snapclient](https://github.com/c-MM/esphome-snapclient)
external component, which is a work in progress: it owns the I2S output itself,
exposes no ESPHome media player, and is controlled entirely from the Snapcast
server. Set `snapcast_server_ip` in the config before building.

These two are mutually exclusive - both want the I2S output - which is why they
are separate configs rather than two toggles.

The old `media_player: platform: i2s_audio` setup that these configs replace is
still in [legacy/](legacy/). It played a URL that Home Assistant pushed to it;
it could not play in sync with other speakers, and it has no equivalent of the
Sendspin pipeline's announcement ducking.

## Feature toggles

Optional hardware is selected by `enable_*` substitutions at the top of each
board config:

```yaml
substitutions:
  enable_led: "true"
  enable_ir: "false"
```

Anything that is not `"true"` (case-insensitive, quoted or bare) turns the
feature off. A disabled feature is **not compiled in at all**: the toggle is
part of the package path, and the "off" branch resolves to
`packages/empty.yaml`, which contributes nothing. So a board that has no IR
sensor fitted, or a DIY build with no screen, costs no flash and claims no GPIO
for it.

```yaml
packages:
  ir: !include ../packages/${ 'ir-receiver' if enable_ir|string|lower == 'true' else 'empty' }.yaml
```

Toggles that depend on each other are checked by a `toggle_guard` entry at the
end of the `packages:` block. It resolves to an empty mapping when the
combination is fine and to an undefined variable when it is not, so the build
fails naming the conflict instead of dying somewhere inside a package. The RFID
configs use one to catch `enable_effects` without `enable_led`.

Toggles that default to **off** are the ones whose hardware is not verified on
every revision - `enable_battery`, `enable_charger`, `enable_rotary`. Read the
header of the matching package before turning them on; a floating ADC pin in
particular reads as a plausible but entirely fake voltage rather than as an
error.

## Packages

### Core

| Package | Purpose |
|---|---|
| `audio.yaml` | I2S output, mixer and resamplers - the speaker stack every player feeds |
| `sendspin.yaml` | Sendspin player, announcement ducking, media player entity |
| `sendspin-no-light.yaml` | Same without the RGB LED handlers, for boards with no LED |
| `sendspin-addon-esp32.yaml` | IRAM and codec-memory tuning needed on the classic ESP32 |
| `sendspin-addon-amp-unmute.yaml` | Raises the amp enable switch on play, drops it on idle |
| `snapclient.yaml` | Snapcast client (external component), owns its own I2S output |
| `monitoring.yaml` | Uptime, heap, temperature, log level control, restart button |
| `monitoring-wifi.yaml` | Wi-Fi signal, IP and MAC |

### Hardware

| Package | Purpose |
|---|---|
| `amp-switch.yaml` | GPIO switch for the speaker/amp enable line |
| `light.yaml` | WS2812 RGB LED or LED bar (`num_leds`) |
| `light-effects.yaml` | Thunder / Ocean / Forest / Summer ambient effects |
| `ir-receiver.yaml` | IR receiver, exposed to Home Assistant as an infrared entity |
| `spi.yaml` | The shared SPI bus - include once, when any SPI device is used |
| `rfid-rc522.yaml` | RC522 reader, tag logging and `tag_scanned` events |
| `display-tft.yaml` | ILI9341 TFT: clock and playback state |
| `touchscreen-xpt2046.yaml` | XPT2046 touch controller (logs touches only) |
| `rotary-encoder.yaml` | Rotary encoder for volume, press for play/pause |
| `monitoring-battery.yaml` | Battery voltage through the on-board divider |
| `monitoring-charger.yaml` | External power present / charging status |
| `empty.yaml` | The no-op "off" branch of a feature toggle |

Every package starts with a header that lists the substitutions it needs and
the packages it depends on. Packages are included by relative path, so a
checkout builds with no network access beyond the toolchain and the fonts.

Most of these came from the sister repository
[esp32-audio-dock](https://github.com/sonocotta/esp32-audio-dock), which runs
the same package layout across a larger board family. Keeping the names and
substitutions identical means a fix can be moved between the two repositories
unchanged.

### Writing a new package

A package is a plain ESPHome fragment. It reads its board-specific values from
substitutions rather than hardcoding pins, and it uses stable `id`s so other
packages can extend it:

```yaml
# ============================================================
# What this is
# ============================================================
# Requires substitutions:
#   - my_pin
# ============================================================

switch:
  - platform: gpio
    id: my_switch
    pin: ${my_pin}
```

To extend something another package declared, use `!extend` with its id - this
is how `sendspin-addon-amp-unmute.yaml` adds playback handlers to the media
player that `sendspin.yaml` created. ESPHome appends to lists when it merges
packages, so an addon's actions run after the ones already there.

## RFID tags

The RFID edition reads MIFARE tags with an RC522 on the SPI bus. Out of the
box, `rfid-rc522.yaml` does three things with every tag it sees:

1. logs it at INFO (`RFID tag scanned: 04-f1-2e-fa`), so UIDs can be collected
   over USB or OTA logs with no Home Assistant in the loop,
2. publishes it to the **Last Tag UID** text sensor, so it can be read off the
   device page,
3. fires a Home Assistant `tag_scanned` event.

The `tag_scanned` event is what the **When a tag is scanned** automation
trigger and the Settings → Tags panel use. Mapping a tag to a playlist is a
Home Assistant automation, so new tags need no reflash - that is why no UID is
hardcoded in the config.

For a board that must work with Home Assistant unreachable, add per-tag binary
sensors to the board config and act on them locally:

```yaml
binary_sensor:
  - platform: rc522
    uid: 04-F1-2E-FA
    name: "Bedtime Playlist Tag"
    on_press:
      - media_player.play_media:
          id: external_media_player
          media_url: http://.../bedtime.flac
```

Those entries have to live in the board config (or a package of your own),
because each is specific to one tag.

## Secrets

Credentials live in `firmware/esphome/secrets.yaml`, which is not tracked.
Copy the template and fill it in:

```bash
cp secrets.yaml.example secrets.yaml
```

```yaml
wifi_ssid: "your_wifi_ssid"
wifi_password: "*********"
ota_password: "*********"
```

The key names are the ones ESPHome itself generates, so these configs can also
be dropped into an existing ESPHome or Home Assistant add-on setup as-is.

> **Note:** the configs in `legacy/` use the older `esphome_wifi_ssid` /
> `esphome_wifi_password` / `esphome_ota_password` names. If you still build
> one of those, add those keys to your `secrets.yaml` as well.

Each board directory holds a tracked `secrets.yaml` symlink pointing at the
file above. It has to be tracked: ESPHome resolves `!secret` relative to the
config file's own directory and does not look one level up.

## VS Code tasks

Run them with **Terminal → Run Task**, or ⇧⌘B for the default build task. All
of them act on the file open in the editor, except "Validate All Configs" and
"Set Up venv".

| Task | What it does |
|---|---|
| ESPHome: Set Up venv | Creates `.venv` and installs the pinned ESPHome |
| ESPHome: Validate Current File | `esphome config` - fast, no compile |
| ESPHome: Validate All Configs | Runs `validate-all.sh` over every board config |
| ESPHome: Build Current File | Full compile (default build task) |
| ESPHome: Build and Upload OTA | Compile and upload over the network |
| ESPHome: Build and Upload over USB | Finds the serial port itself |
| ESPHome: Build and Upload over USB (pick port) | Asks for the port - use this with several boards connected |
| ESPHome: Logs over USB (pick port) | Serial log only, no build |
| ESPHome: Clean Build Files | Drops the build tree for the open config |

## Validation and CI

Locally:

```bash
./validate-all.sh                    # every board config, seconds each
.venv/bin/esphome config <config>    # one config
.venv/bin/esphome compile <config>   # full build
```

`validate-all.sh` expands the packages and validates the merged configuration
of every `*/[!s]*.yaml` under this directory, skipping `packages/` (building
blocks, not valid alone) and `legacy/`. It creates `secrets.yaml` from the
example if there is none, because validation needs the keys to exist.

In CI, [.github/workflows/build-esphome-configs.yml](../../.github/workflows/build-esphome-configs.yml)
runs the same two steps over a matrix of all board configs on every push and
pull request that touches `firmware/esphome/**`:

1. **validate** - `esphome config` in the official container. Seconds per
   config, so a typo in a shared package is reported before any toolchain is
   downloaded.
2. **build** - full `esphome compile`, only once every config validates. A
   broken shared package would otherwise fail every matrix entry in parallel
   and take a quarter of an hour to say so.

Both mount the whole `firmware/esphome` tree as `/config`, not just the board
directory, because the configs reach their packages by relative path.

Validation is not a compile: it checks structure, pin validity and component
options, but not the C++ in a `lambda:`. A change to a lambda needs a compile
to be checked, which is what the build stage is for.

## Pin reference

The authoritative pin tables, including what moved between revisions, are in
the [repository README](../../README.md#pin-definitions). The pins each config
uses are in its `substitutions:` block, with a comment wherever a revision
differs. The notable ones:

| Function | Loud-ESP / Mini | RFID Edition |
|---|---|---|
| I2S LRCLK / BCLK / DOUT | GPIO25 / GPIO26 / GPIO22 | GPIO25 / GPIO26 / GPIO22 |
| RGB LED | GPIO33 (1 LED) | GPIO33 (12 LEDs) |
| Amp / speaker enable | not wired | GPIO13 |
| IR receiver | GPIO00 (full size only) | GPIO04 |
| SPI clk / mosi / miso | GPIO18 / GPIO23 / GPIO19 | GPIO18 / GPIO23 / GPIO19 |
| TFT cs / dc / reset | GPIO05 / GPIO04 / GPIO32 (rev F) | - |
| Touch cs / irq | GPIO02 / GPIO21 (rev F) | - |
| RC522 cs | - | GPIO05 |
| Battery ADC | GPIO34 | GPIO36 |

Two warnings ESPHome prints for these boards are expected and harmless:
GPIO5 and GPIO12 are strapping pins, sampled only at reset, and the boards
wire them to the RC522 chip select and the external-power sense on purpose.

Pins marked "VERIFY" in a config - the rotary encoder on the RFID edition -
are taken from commented-out blocks in the configs these replaced, and the rev F
and rev H pin tables disagree about them. Check the schematic for your board
before enabling those features.

## Legacy configs

[legacy/](legacy/) holds the configs these replaced. They are **not** built or
validated by CI and they do not compile against current ESPHome (the `ota:`
syntax alone has changed since), so treat them as reference material:

| Config | Why it is kept |
|---|---|
| `loud-esp.yaml` | The original full-size config: i2s_audio media player, ILI9341 + XPT2046, Samsung IR volume handling |
| `loud-esp-mini.yaml` | The original mini config |
| `loud-esp-mopidy-monitor.yaml` | A standalone project: a Mopidy now-playing monitor on the TFT. Not just a board config, so there is no modular replacement for it |
| `loud-esp-rfid.yaml` | The config the RFID edition work started from, including the commented-out blocks the rotary, battery and button pin guesses come from |

If you want to bring one of them forward, the pieces are mostly in `packages/`
already - what is missing is the display layout and the IR code mapping.

## Further reading

- [ESPHome documentation](https://esphome.io/)
- [Music Assistant](https://music-assistant.io/)
- [esp32-audio-dock](https://github.com/sonocotta/esp32-audio-dock) - sister
  repository, same package layout, more boards and a Sendspin TFT UI for the
  ESP32-S3 boards
- [Loud-ESP hardware documentation](../../README.md)
