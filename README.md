<p align="center">
  <img src="assets/store_icon.png" alt="IGate APRS icon" width="96" />
</p>

<h1 align="center">IGate APRS</h1>

<p align="center">Portable APRS iGate for the M5Stack CardputerZero: RTL-SDR + Direwolf on 144.800 MHz,
LoRa-APRS with the Cap LoRa-1262, everything gated to APRS-IS.</p>

<p align="center">
  <img src="screenshot/home.png" alt="Dashboard" width="320" />
  <img src="screenshot/packets.png" alt="Packet log" width="320" />
</p>

## What it does

- **VHF APRS receive** (AFSK 1200 on 144.800 MHz, or any other frequency) with an RTL-SDR dongle on
  the USB port. The app runs `rtl_fm`, measures the audio level and feeds the audio to its own
  private `direwolf` instance; decoded frames come back over KISS TCP.
- **APRS-IS gating** of everything heard on RF, following the
  [IGate rules](https://www.aprs-is.net/IGating.aspx): `qAO` q-construct (receive-only iGate),
  no gating of `TCPIP`/`TCPXX`/`NOGATE`/`RFONLY` paths or queries, third-party unwrapping,
  30 s duplicate filter. Verified login with the passcode computed from your callsign (or your own).
- **LoRa-APRS** (433.775 MHz SF12 by default) with the M5Stack Cap LoRa-1262: received packets are
  gated to APRS-IS too (`<\xff\x01` + TNC2 framing, compatible with the common LoRa-APRS trackers
  and iGates).
- **Optional transmit** (amateur licence required, off by default): position beacon on LoRa, and a
  VHF → LoRa cross-band bridge (rate limited, the path gets `MYCALL*`).
- **iGate beacon** on APRS-IS (symbol `R&`, every 30 min) once position and callsign are set.
- Live **packet log**, **heard list** with distance/bearing, and a **radar** view of the stations
  around you. Nearby APRS-IS traffic (server filter `m/25`) is shown as NET.

## Hardware

| Part | Notes |
| --- | --- |
| M5Stack CardputerZero | Debian 13 image with APPLaunch |
| RTL-SDR dongle (R820T/R828D) | on the USB-A port, VHF antenna for 2 m |
| M5Stack Cap LoRa-1262 (optional) | on the EXT header. The Cap is matched for 868–923 MHz: on 433 MHz it works, with reduced range |

The Debian package depends on `direwolf` and `rtl-sdr`, so both are installed with the app.

## Keys

| Page | Keys |
| --- | --- |
| 4 Home | `B` beacon now, `ENTER` packet log, `T` theme |
| 5 Log | `↑/↓` select, `ENTER` detail, `G` filter all/RF/gated, `E` clear. Marks: `^` gated, `x` not gated, `>` sent on LoRa |
| 6 Heard | `↑/↓` select, `ENTER` detail, `S` sort time/distance, `R` RF only |
| 7 Radar | `←/→` select station, `↑/↓` zoom, `A` automatic range |
| 8 Cfg | `↑/↓` row, `←/→` change, `ENTER` edit text / toggle; in the editor `ENTER` save, `ESC` cancel, `DEL` erase |

Arrows are Fn+F/X/Z/C (bare F/X/Z/C also work outside text fields). `ESC` then `←/→` moves along the
tab bar, hold `ESC` to exit.

## First setup

1. Cfg → **Callsign**: your licensed call, e.g. `IS0ABC-10`. Nothing is gated with `N0CALL`.
2. Cfg → **Latitude / Longitude**: decimal degrees or APRS form (`3913.43N`). Needed for beacons,
   distances and the radar.
3. Plug the RTL-SDR: the Home page shows `VHF receiving` and the audio level. Tune **RTL gain** and
   **RTL ppm** if packets are weak (direwolf's "last lvl" around 50 is ideal).
4. Home shows `GATING` when APRS-IS is connected and verified.

## Configuration

`/etc/igate-aprs.conf` (packaged) is copied to `~/.config/igate-aprs/igate-aprs.conf` on the first
change made on the device. Sections `[station]`, `[aprsis]`, `[vhf]`, `[lora]` are rewritten by the
app; `[radio]` (SX1262 wiring) is only read. Every key is documented in the file.

## Build

Everything builds in the shared container (`cardputerzero-dev`, Debian trixie with SDL2, the aarch64
cross compiler and direwolf for the tests):

```sh
alias czb='podman run --rm --userns=keep-id -v "$PWD":/src -w /src cardputerzero-dev'
czb cmake --preset linux-x86-64 && czb cmake --build --preset linux-x86-64-dbg   # simulator
czb ctest --test-dir build/linux-x86-64 -C Debug --output-on-failure            # tests
czb cmake --workflow --preset cp0-cross-package                                 # dist/IGateAPRS_<ver>_arm64.deb
```

The desktop build uses simulated VHF, LoRa and APRS-IS traffic (title shows `[SIM]`).

### Tests

- `aprs`: AX.25/KISS, APRS decoding checked against reference decodes from the independent Python
  library **aprslib** (`tests/gen_aprslib_vectors.py`), passcodes, IGate rules, LoRa framing and
  airtime, iGate core (gating, dupes, beacons, bridge).
- `services`: the real `direwolf` decoding AFSK audio produced by `gen_packets` through a fake
  `rtl_fm`, a local fake APRS-IS server (login, verified/unverified, traffic both ways) and the LoRa
  worker with a simulated radio.

## Layout

```text
src/aprs        AX.25, KISS, TNC2, APRS decoder, IGate rules, LoRa-APRS framing (pure C++)
src/igate       settings + iGate core (log, heard list, gating, beacons, bridge)
src/platform    vhf/ (rtl_fm + direwolf), net/ (APRS-IS), radio/ (SX1262 + LoRa worker),
                runtime/ (wiring), sim/ (desktop only), proc/ (child processes)
src/view        Home, Log, Heard, Radar, Cfg screens (LVGL 9.5)
```

## Credits and license

IGate APRS by **MarcS7 - IS0LTD**. GPL-3.0-or-later (see `LICENSE`). Files derived from the
CardputerZero application template keep their MIT notice (`LICENSES/MIT-M5Stack-Template.txt`).
Uses [Dire Wolf](https://github.com/wb2osz/direwolf) and [rtl-sdr](https://osmocom.org/projects/rtl-sdr)
as external programs.
