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
- [Front panel buttons](#front-panel-buttons)
- [The LED bar as a display](#the-led-bar-as-a-display)
- [Sleep](#sleep)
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
| `loud-esp-rfid-edition/loud-esp-rfid-sendspin.yaml` | Loud-ESP RFID Edition | Sendspin | I2S audio, speaker power switch, 12-LED RGB bar as a [status display](#the-led-bar-as-a-display) (plus the ambient effects), IR receiver, RC522 RFID reader, [five transport buttons](#front-panel-buttons) and a rotary encoder on the Sendspin group, [deep sleep](#sleep); battery and charger sense available via toggles |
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
sendspin config uses three: `enable_effects` and `enable_cover_art` both need
`enable_led`, and `enable_sleep` needs `enable_rotary`, because the encoder is
the only input that can wake the chip.

On the RFID Edition every toggle defaults to **on**: its pins were read off the
rev G schematic export (see [Pin reference](#pin-reference)) and the build runs on
hardware. On the full-size and Mini boards `enable_battery` still defaults to off
because the divider ratio there is unconfirmed - read the header of
`monitoring-battery.yaml` first. A floating ADC pin reads as a plausible but
entirely fake voltage rather than as an error, which is the failure worth
avoiding.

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
| `light-status.yaml` | The RGB bar as a [status display](#the-led-bar-as-a-display): connection, volume, tags, playback |
| `light-status-addon-cover-art.yaml` | Colours the bar from the album art (Sendspin artwork slot + `cover_color.h`) |
| `light-status-addon-rfid.yaml` | The bar's green tag animation, wired to the RC522 |
| `ir-receiver.yaml` | IR receiver, exposed to Home Assistant as an infrared entity |
| `spi.yaml` | The shared SPI bus - include once, when any SPI device is used |
| `rfid-rc522.yaml` | RC522 reader, tag logging and `tag_scanned` events |
| `display-tft.yaml` | ILI9341 TFT: clock and playback state |
| `touchscreen-xpt2046.yaml` | XPT2046 touch controller (logs touches only) |
| `rotary-encoder.yaml` | Rotary encoder: a turn is the Sendspin group's volume |
| `buttons-addon-media-player.yaml` | The [front panel buttons](#front-panel-buttons) and the encoder press, on the Sendspin group |
| `sleep.yaml` | [Deep sleep](#sleep) when idle, woken by the encoder |
| `sleep-addon-led.yaml` | Blanks the RGB bar before sleeping - WS2812s hold their colour |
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

## Front panel buttons

On the RFID Edition the five panel buttons and the encoder's push button are
transport controls for the **Sendspin group**, not for this one speaker - a
press moves everything Music Assistant has grouped with it, which is also what
the encoder's volume does.

| Button | Action |
|---|---|
| BTN_1 | mute / unmute the group |
| BTN_2 | previous track |
| BTN_3 | play / pause |
| BTN_4 | next track |
| BTN_5 | loop mode: off → all → one → off |
| encoder press | play / pause, the same as BTN_3 |

`BTN_1`..`BTN_5` are schematic nets, and which cap in the enclosure carries
which net is a silkscreen question. Press each one and read the log - every
press is still logged with its net name and expander input:

```
[button] BTN_3 pressed (expander input 2)
```

If the caps come out in the wrong order, move the handlers in
`buttons-addon-media-player.yaml` rather than rewiring.

Three of these depend on what the server will accept. Pausing a group is always
allowed; starting it again is not, because after a stop Music Assistant moves
the device into a group of its own that refuses `play` - so play/pause falls
back to this speaker's own player, which resumes whatever was last streamed to
it. Loop mode follows the repeat mode the server reports and steps over modes it
will not take, and says so in the log when there is nothing it can do. Next and
previous are sent blind: a server that does not want them ignores them.

A mute with nothing to show for it is indistinguishable from a fault, so the
LED bar flashes the volume bar in red when the group is muted and in blue when
it is not - from any source, the button, Music Assistant or the Home Assistant
app. Loop mode has no indicator on the bar; the log and Music Assistant's own
UI are where it shows.

## The LED bar as a display

The RFID Edition has no screen, so the 12-LED bar is the display. One
addressable effect, **Status**, renders everything on it from a handful of
globals - no package writes to the LEDs directly, which is what keeps a volume
change from half-overwriting a tag read.

| What | The bar shows |
|---|---|
| Connecting to Wi-Fi | first third of the bar sweeping amber |
| Connecting to Home Assistant | first third dim, second third sweeping blue |
| Connecting to Music Assistant | two thirds dim, last third sweeping violet |
| Tag on the reader | green bar fills in ~350 ms and holds; empties again when the tag is lifted |
| Volume changed | blue bar at the group's volume, for about 1.6 s - red while the group is muted |
| Announcement playing | whole bar breathing cyan |
| Playing | the album art colour, with a slow wave along the bar |
| Idle | static dim yellow |

They are a priority, not a sequence: an announcement wins over everything, then
the connection stages, then a tag, then the volume, and the playing/idle colour
is what is left. Each state ends on its own - nothing can leave the bar stuck
in one.

The three connection stages are one display, a third of the bar each, so a
device coming up fills left to right and a stall is readable: a bar stuck
sweeping its middle third means Wi-Fi is up and Home Assistant is not. Once
audio is playing the connection display stands down, so a Home Assistant
restart mid-track does not take the bar over.

The bar is still a normal Home Assistant light. Its brightness slider scales
everything above (the effect writes its own dim levels and the light's
brightness is applied on top), and picking one of `light-effects.yaml`'s ambient
effects replaces the status display until **Status** is selected again. Every
colour and level is a substitution in `light-status.yaml`, so a bar that is too
bright for a bedroom is a one-line change in the board config.

### The album art colour

`light-status-addon-cover-art.yaml` asks the Sendspin server for a 64x64 copy of
the album art, decodes it on the device, and uses its dominant colour as the
playing colour. The colour is a weighted hue histogram rather than an average,
because averaging a whole cover turns every one of them to mud; `cover_color.h`
explains the method and why Sendspin's own colour role cannot be used (ESPHome
does not compile that role into the client).

It is a separate package because it is the one part of the bar with a real
memory cost: a frame buffer and a JPEG decoder, both in PSRAM, plus a decode per
track. On the classic ESP32 the audio pipeline is what the heap is tight for, so
if a board misbehaves this is the first thing to drop - set `enable_cover_art`
to `"false"` and the playing state falls back to the idle yellow with the wave
still running.

## Sleep

The RFID Edition runs off a LiPo cell, and an ESP32 holding a Wi-Fi association
is most of the power budget. `sleep.yaml` puts the chip into deep sleep once
nothing has happened for `sleep_after` (5 minutes by default).

**It is off by default.** The **Sleep Enabled** switch starts off and the device
never sleeps until it is switched on in Home Assistant, because sleeping is not
free: a sleeping speaker is gone from Home Assistant and out of Music
Assistant's group, and coming back costs a boot plus a Wi-Fi and a server
handshake - which is what the bar's connection display is showing when it does.
On USB power there is no reason to pay that.

Idle means nothing playing, nothing being announced, and no turn of the encoder.
The timer restarts on a turn of the knob and whenever playback stops or pauses,
and the conditions are checked again when it expires, so the device cannot fall
asleep mid-track. A tag read or a button press that starts playback restarts it
through the media player. An OTA update blocks sleep for the rest of the run.

**Only the encoder wakes it.** Deep sleep wakes on one RTC pin, and of this
board's inputs only the encoder's two phases qualify: the panel buttons and the
encoder's own push button arrive through the I2C expander, which is powered down
and cannot wake anything. Turning the knob either way drags phase A low, which
is the wake-up; that first detent is spent waking, so it does not also change
the volume.

On the way out the amplifiers are switched off and the bar is blanked -
WS2812s hold their last colour for as long as they have power, so a bar that is
not blanked stays lit all night.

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

For the full-size and Mini boards the authoritative tables, including what moved
between revisions, are in the [repository README](../../README.md#pin-definitions).

For the **RFID Edition rev G** the table below is derived from the EasyEDA
schematic export rather than from a pin table, so it is authoritative - the
net names are the designer's own:

| ESP32 pin | Net | Used for |
|---|---|---|
| GPIO25 / GPIO26 / GPIO22 | I2S_WS / I2S_CLK / I2S_DATA | I2S audio out |
| GPIO13 | DAC_EN | amplifier enable |
| GPIO33 | RGB_LED | WS2812 bar, 12 LEDs |
| GPIO04 | IR_IN | IR receiver |
| GPIO18 / GPIO23 / GPIO19 | SPI_CLK / SPI_MOSI / SPI_MISO | SPI bus |
| GPIO05 | SPI_CS | RC522 chip select (P1 pin 1, labelled SDA on the module) |
| GPIO21 / GPIO27 | I2C_DATA / I2C_CLK | I2C bus, 10K pull-ups to 3V3 |
| GPIO32 | PCA_INT | PCA9555 INT#, open-drain, 10K pull-up |
| GPIO35 / GPIO34 | R_A / R_B | rotary encoder A/B (the configs map these to `pin_b`/`pin_a` - see below). GPIO34 is also the [deep sleep](#sleep) wake-up pin |
| GPIO36 (SENSOR_VP) | BAT_ADC | battery divider, R30 1M / R36 510K |
| GPIO39 (SENSOR_VN) | BAT_CHRG | charger CHRG#, active low |
| GPIO12 | BAT_POWR | charger STDBY#, active low |
| GPIO14 / GPIO15 / GPIO02 | SD_HOST_CLK / CMD / D0 | SD card over 1-bit SDIO (not configured yet) |
| GPIO00 | GPIO0 | boot select |

The front panel buttons are not on GPIOs at all. They hang off the PCA9555PW
expander (U9) at I2C address `0x20` (A0/A1/A2 grounded), on port 0:

| Expander input | U9 pin | Net |
|---|---|---|
| 0 | 4 | BTN_5 |
| 1 | 5 | BTN_4 |
| 2 | 6 | BTN_3 |
| 3 | 7 | BTN_2 |
| 4 | 8 | BTN_1 |
| 5 | 9 | R_BTN - the rotary encoder's push button |

Port 1 (IO1_0..IO1_7) is unused. Note that `BTN_n` runs backwards against
the input index, which is why the entities are named after the net rather than
the index.

The rotary encoder is the one place where the config deliberately disagrees with
the schematic: `rotary_a_pin` is GPIO34 and `rotary_b_pin` is GPIO35, the opposite
of the `R_A`/`R_B` labels. ESPHome's `pin_a`/`pin_b` determine which direction of
rotation counts as clockwise, so this pairing is the one that makes a clockwise
turn raise the volume - confirmed on hardware. Matching the labels instead just
inverts it.

Two warnings ESPHome prints for these boards are expected and harmless: GPIO5 and
GPIO12 are strapping pins, sampled only at reset, and the boards use them for the
RC522 chip select and the charger standby line on purpose.

### Rebuilding this table

[tools/easyeda-netlist.py](tools/easyeda-netlist.py) turns an EasyEDA schematic
JSON export into a netlist:

```bash
python3 tools/easyeda-netlist.py ../../hardware/loud-esp-rfid-edition/rev-g/SCH_*.json \
  | grep -A4 '^NET I2C'
```

EasyEDA stores no net assignments - connectivity is geometric - so the script
rebuilds it from wires, pin dots, junction markers and net labels. Worth reaching
for before trusting any pin that a config comments as unverified. The PDF export
is no use for this: its text is outlined vectors, so nothing can read the labels
out of it.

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
