# Flight Radar

A live aircraft radar on a round 2.1 inch touchscreen. Over Wi-Fi the display fetches ADS-B data for aircraft around your home location and shows them as blips on a classic radar, alongside the time and the current weather.

> **Status:** work in progress. The firmware builds, but it has not been tested on the board yet.

## Screens

<p align="center">
  <img src="docs/design/schermen/radar.gif" width="320" alt="Radar screen with rotating sweep and aircraft">
</p>

<table>
<tr>
<td align="center"><img src="docs/design/schermen/radar-3.png" width="220" alt="Radar"><br>Radar</td>
<td align="center"><img src="docs/design/schermen/klok.png" width="220" alt="Clock"><br>Clock</td>
<td align="center"><img src="docs/design/schermen/weer.png" width="220" alt="Weather"><br>Weather</td>
</tr>
</table>

These are designs; the firmware is still in development.
The [live preview](https://micro-botica.github.io/flight-radar/) runs the current firmware UI in your browser (see [simulator](simulator/README.md)).
All screens are in [docs/design/schermen](docs/design/schermen/README.md).

## Features

Planned for the first version:

- Live aircraft within an adjustable radius around your location
- Radar view with range rings, a north indicator and a rotating sweep
- A clear message when no aircraft are in range, with a button to look further (20, 40 or 80 km)
- Aircraft icons pointing in their direction of flight, with callsign
- Tap an aircraft for details: type, altitude, speed and distance
- Swipe between radar, clock and weather, with page dots. Swipe up on the radar for the aircraft list, down for settings
- List of nearby aircraft, nearest first, with type, altitude and distance, scrollable with an arc-shaped scroll bar
- Clock, automatically synchronised over the internet
- Current weather for your location, with a forecast for the next 4 hours. Weather data by [Open-Meteo.com](https://open-meteo.com/) (CC BY 4.0), fetched every 15 minutes
- Configuration over Wi-Fi without touching the code, plus over-the-air updates

Ideas for later are listed as optional milestones on the [project board](https://github.com/orgs/micro-botica/projects/1).

## Managing location profiles

Once the radar is on your Wi-Fi, open `http://flightradar.local` on a phone on the same network (or use the IP address from the serial log). There you can add, edit, activate and delete location profiles. The active profile cannot be deleted. The page has no login, so only use it on a network you trust. See `docs/system-testing.md` for what is still to be verified on the board.

## Hardware

The whole project runs on a single board, with no extra sensors or modules:

**[Waveshare ESP32-S3-Touch-LCD-2.1](https://docs.waveshare.com/ESP32-S3-Touch-LCD-2.1?variant=ESP32-S3-Touch-LCD-2.1)**

| Component | Specification |
|---|---|
| Microcontroller | ESP32-S3, dual core 240 MHz, Wi-Fi and Bluetooth LE |
| Memory | 16 MB flash, 8 MB PSRAM |
| Display | 2.1 inch round IPS, 480x480, ST7701S driver |
| Touch | Capacitive, CST820 controller |
| Other | RTC (PCF85063A), IMU (QMI8658), buzzer, microSD slot |

Available from, among others, [TinyTronics](https://www.tinytronics.nl/nl/development-boards/microcontroller-boards/met-wi-fi/waveshare-esp32-s3-met-2.1-inch-rond-ips-display-met-touchscreen-en-imu). The enclosure will be 3D printed; the files will go in `enclosure/`.

## Tech stack

- **Framework:** Arduino via [PlatformIO](https://platformio.org/)
- **UI:** [LVGL](https://lvgl.io/), which can also run as a simulator on a PC
- **Aircraft data:** [adsb.lol](https://adsb.lol/), with [adsb.fi](https://adsb.fi/) as fallback (see [decisions](docs/decisions.md)), parsed with [ArduinoJson](https://arduinojson.org/)
- **Weather data:** to be chosen during the kick-off

## Project structure

```
flight-radar/
├── firmware/            # PlatformIO project for the board
│   ├── src/
│   │   ├── data/        # Wi-Fi, API clients, parsing
│   │   ├── ui/          # LVGL screens, navigation, radar, touch, theme.h and fonts/
│   │   └── model/       # Aircraft model and geo calculations
│   └── include/         # e.g. secrets.example.h
├── simulator/           # The firmware UI on a PC or in the browser (preview per PR)
├── enclosure/           # 3D print files for the enclosure
└── docs/
    ├── decisions.md     # why we made which choices
    ├── design/          # style guide (colors, fonts, sizes)
    ├── releases/        # release notes template and images per version
    └── system-testing.md # open checks that need the board, and how to run them
```

This structure will be set up during milestone 1.

## Getting started

Build and flash instructions will follow once the PlatformIO project is in place. Roughly, it will look like this:

1. Install [VS Code](https://code.visualstudio.com/) with the PlatformIO extension.
2. Clone this repository.
3. Copy `firmware/include/secrets.example.h` to `firmware/include/secrets.h` (for example `cp firmware/include/secrets.example.h firmware/include/secrets.h`) and fill in your Wi-Fi details. `secrets.h` is ignored by Git and is only meant for development; end users set up the display with their phone: without a known Wi-Fi network the display starts an access point `Radar-XXXX` and shows a QR code. Scan it, pick your Wi-Fi network and enter your postcode on the page that opens.
4. Connect the board over USB-C and click **Upload** in PlatformIO.

## Releases

Finished versions are on the [releases page](https://github.com/micro-botica/flight-radar/releases). You do not need PlatformIO to install one.

| File | Use | Address |
|---|---|---|
| `flight-radar-vX.Y.Z-full.bin` | New board, or start again from scratch. Erases saved Wi-Fi and location profiles | `0x0` |
| `flight-radar-vX.Y.Z-update.bin` | Newer version on a board that already runs Flight Radar. Keeps the settings | `0x10000` |

To install:

1. Open [esptool-js](https://espressif.github.io/esptool-js/) in Chrome or Edge.
2. Connect the board over USB-C, click **Connect** and pick the board. If it does not show up, hold BOOT, press RESET and release BOOT.
3. Choose the file, enter the address from the table and click **Program**.
4. Press RESET. A new board shows a QR code to set up Wi-Fi and your location.

A release never contains Wi-Fi details or API keys.

### Making a release

**What goes into which release.** Each release matches milestones on the project board: v0.1.0 is what works on the board now, v0.2.0 completes milestones 02 and 03 (data and radar), v0.3.0 milestone 05 (interaction) and v1.0.0 milestone 06 (finishing). `main` is always the next release. When a release gets its first test version (`-beta1`), a branch `release/vX.Y` is made from `main`. Only fixes for that release go into that branch, each fix is merged back into `main` as well, and the release is tagged on that branch. Work for the next release is merged into `main` right away.

Every release gets short release notes in Dutch with screenshots and a few GIFs of the screens. The images live in the repository under `docs/releases/<version>/`, not as files on the release: a release has exactly three files, `-full.bin`, `-update.bin` and `SHA256SUMS.txt`.

1. Build the native simulator ([simulator/README.md](simulator/README.md)) and make the images:

   ```
   pip install pillow
   python tools/release_media.py v0.1.0
   ```

   This runs the simulator in capture mode (`SIM_CAPTURE`) and writes one PNG per screen (radar, list, clock, weather, no aircraft, the Wi-Fi status screens and the setup QR code) and two GIFs (radar sweep, swiping between screens) to `docs/releases/v0.1.0/`. The aircraft come from the recording and the time is fixed, so the images only change when the UI changes.
2. Copy [docs/releases/TEMPLATE.md](docs/releases/TEMPLATE.md) to `docs/releases/v0.1.0/notes.md`, replace `vX.Y.Z` with the version and fill in what is new and the known issues.
3. Open a pull request with the images and the notes and merge it into `main`. The image links in the notes point to the tag, so they only work once the images are on `main` before the tag is made.
4. Create the release from an up-to-date `main`. The notes come first, GitHub's list of merged pull requests is added below them:

   ```
   gh release create v0.1.0 --target main --title "Flight Radar v0.1.0" \
     --notes-file docs/releases/v0.1.0/notes.md --generate-notes
   ```

   Add `--prerelease` for a version such as `v0.2.0-beta1`. On the website works too: [Draft a new release](https://github.com/micro-botica/flight-radar/releases/new), type the tag, pick `main`, paste the notes, click **Generate release notes** and then **Publish release**.
5. After a few minutes the workflow has added the firmware files. To change the notes afterwards: `gh release edit v0.1.0 --notes-file docs/releases/v0.1.0/notes.md` (this replaces the whole text, so paste the generated list back in if you want to keep it).

Versions are `vMAJOR.MINOR.PATCH`: raise the last number for fixes, the middle one for new features and the first one for big changes. We stay on `v0.x` until everything works on the board. A tag such as `v0.2.0-beta1` is meant for testing; tick **Set as a pre-release** for it.

## Roadmap

We work in milestones, which you can find on the [project board](https://github.com/orgs/micro-botica/projects/1) and under [milestones](https://github.com/micro-botica/flight-radar/milestones?sort=title&direction=asc):

| # | Milestone | Scope |
|---|---|---|
| 0 | Kick-off | Choose data source, data model and division of work |
| 1 | Hello screen | Display, touch and CI build working |
| 2 | Data in | Wi-Fi, aircraft data and time synchronisation |
| 3 | Radar view | Aircraft on the radar, starting with mock data |
| 4 | Clock and weather | Time and weather on the screen |
| 5 | Interaction | Details, zooming, colours and night mode |
| 6 | Finishing touches | Settings page, over-the-air updates and enclosure |
| 7 to 14 | Optional | Ideas for further development |

## Contributing

The full working agreements are in [CONTRIBUTING.md](CONTRIBUTING.md). In short:

- Every change goes through its own branch and a pull request to `main`.
- Link your PR to an issue with `Closes #nr` in the description, so the issue moves along the board automatically.
- The other person reviews the PR before it is merged.
- Wi-Fi passwords and API keys never go into Git, only into your local `secrets.h`.

## Makers

Made by **Maarten** ([@Remotev2](https://github.com/Remotev2)) and **Mick** ([@MVelden1](https://github.com/MVelden1)), with help from [Claude](https://claude.ai) by Anthropic for the setup, planning and programming.

Inspired by the [ESP32 Plane Radar](https://makerworld.com/nl/models/2872376-esp32-plane-radar-live-ads-b-on-a-round-display) project on MakerWorld.

## License

[MIT](LICENSE)
