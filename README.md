# Flight Radar

A live aircraft radar on a round 2.1 inch touchscreen. Over Wi-Fi the display fetches ADS-B data for aircraft around your home location and shows them as blips on a classic radar, alongside the time and the current weather.

> **Status:** work in progress. The first beta releases run on the board and are being tested there.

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

These are the designs that the firmware follows. A photo of the finished board will follow.
The [live preview](https://micro-botica.github.io/flight-radar/) runs the current firmware UI in your browser (see [simulator](simulator/README.md)).
All screens are in [docs/design/schermen](docs/design/schermen/README.md).

## Features

Planned for the first version:

- Live aircraft within an adjustable radius around your location
- Radar view with range rings, a north indicator and a rotating sweep
- A clear message when no aircraft are in range, with a button to look further (20, 40 or 80 km)
- Aircraft icons pointing in their direction of flight, with callsign
- Tap an aircraft on the radar or in the list for details: airline, type, registration, altitude, speed, distance and direction
- Swipe between radar, clock and weather, with page dots. Swipe up on the radar for the aircraft list, down on any of them for settings
- Settings on the device: location profile, range (20, 40 or 80 km) per profile, brightness and automatic night mode, kept after a restart
- A QR code in the settings that opens the profile page on your phone
- The version and build date of the firmware, behind the "i" button in the settings
- Night mode between 23:00 and 7:00: a dark, calm radar with fewer rings, a slower sweep and fewer callsigns
- List of nearby aircraft, nearest first, with type, altitude and distance, scrollable with an arc-shaped scroll bar
- Clock, automatically synchronised over the internet
- Current weather for your location, with a forecast for the next 4 hours. Weather data by [Open-Meteo.com](https://open-meteo.com/) (CC BY 4.0), fetched every 15 minutes
- Without a postcode location (none set, or the lookup failed) the radar still works with a rough location estimated from the internet address of your network, marked "Locatie geschat" until the postcode is known
- Configuration over Wi-Fi without touching the code, plus over-the-air updates

Ideas for later are listed as optional milestones on the [project board](https://github.com/orgs/micro-botica/projects/1).

## Managing location profiles

Once the radar is on your Wi-Fi, open `http://flightradar.local` on a phone on the same network (or use the IP address from the serial log). There you can add, edit, activate and delete location profiles. The active profile cannot be deleted.

The page asks for the six-digit PIN of the board once per phone or browser. To see the PIN, hold your finger on the clock screen of the board for a moment: the PIN replaces the date for 30 seconds. The board makes a random PIN once and keeps it. With "Change PIN" at the bottom of the overview you choose your own six digits; easy ones such as 000000 and 123456 are refused, and other phones and browsers have to log in again. A browser stays logged in for 30 days or until the board restarts. After five wrong PINs nobody can try for 60 seconds. See `docs/system-testing.md` for what is still to be verified on the board.

## Hardware

The whole project runs on a single board, with no extra sensors or modules:

**[Waveshare ESP32-S3-Touch-LCD-2.1](https://docs.waveshare.com/ESP32-S3-Touch-LCD-2.1?variant=ESP32-S3-Touch-LCD-2.1)**

| Component | Specification |
|---|---|
| Microcontroller | ESP32-S3, dual core 240 MHz, Wi-Fi and Bluetooth LE |
| Memory | 16 MB flash, 8 MB PSRAM |
| Display | 2.1 inch round IPS, 480x480, ST7701S driver |
| Touch | Capacitive, CST820 controller |
| Other | I/O expander (TCA9554), RTC (PCF85063A), IMU (QMI8658), buzzer, microSD slot |

The firmware uses the display, the touch controller, the I/O expander (display reset and backlight) and the RTC (keeps the time across a restart). The IMU, buzzer and microSD slot are not used. You also need a USB-C cable that carries data, not only power.

Available from, among others, [TinyTronics](https://www.tinytronics.nl/nl/development-boards/microcontroller-boards/met-wi-fi/waveshare-esp32-s3-met-2.1-inch-rond-ips-display-met-touchscreen-en-imu). The enclosure will be 3D printed; the files will go in `enclosure/`.

## Tech stack

- **Framework:** Arduino via [PlatformIO](https://platformio.org/)
- **UI:** [LVGL](https://lvgl.io/), which can also run as a simulator on a PC
- **Libraries** (pinned in `firmware/platformio.ini`): platform `espressif32@^6.9.0`, `lvgl/lvgl@~8.4.0`, `moononournation/GFX Library for Arduino@~1.5.9` and `bblanchon/ArduinoJson@^7.4.2`. PlatformIO downloads them on the first build.
- **Aircraft data:** [adsb.fi](https://adsb.fi/) open data (`opendata.adsb.fi`), no key, non-commercial use only, parsed with [ArduinoJson](https://arduinojson.org/). adsb.lol allows only 500 requests a day without a key, too few for a fetch every 10 s (#182, see [decisions](docs/decisions.md))
- **Weather data:** [Open-Meteo](https://open-meteo.com/) (`api.open-meteo.com`)
- **Postcode to location:** the PDOK Locatieserver (`api.pdok.nl`), so only Dutch postcodes work
- **IP location fallback:** While no profile has a location, an estimate from the public IP address with [FreeIPAPI](https://freeipapi.com/) (`https://free.freeipapi.com/api/v1/json/`): no key, HTTPS, free for commercial and non-commercial use, 60 requests per minute ([terms](https://freeipapi.com/terms)). The radar asks once per Wi-Fi connection, retries a failure after 5 minutes and never saves the estimate into a profile. The service sees the public IP address of your network.
- **Time:** NTP (`pool.ntp.org`, `time.google.com`)

None of these services needs an account or an API key.

## Project structure

```
flight-radar/
├── firmware/            # PlatformIO project for the board
│   ├── src/
│   │   ├── data/        # Wi-Fi, API clients, parsing, location profiles
│   │   ├── setup/       # First-time setup: access point and setup page for the phone
│   │   ├── ui/          # LVGL screens, navigation, radar, touch, theme.h and fonts/
│   │   └── model/       # Aircraft model and geo calculations
│   ├── include/         # e.g. secrets.example.h
│   └── test_native/     # Tests that run on a PC, without the board
├── simulator/           # The firmware UI on a PC or in the browser (preview per PR)
├── enclosure/           # 3D print files for the enclosure
└── docs/
    ├── decisions.md     # why we made which choices
    ├── design/          # style guide (colors, fonts, sizes)
    ├── releases/        # release notes template and images per version
    ├── startup-animation.md # what the board can do for the startup animation, and the test program
    └── system-testing.md # open checks that need the board, and how to run them
```

## Getting started

To install a finished version without building it yourself, see [Releases](#releases). To build the firmware from source:

### What you need

- The board and a USB-C data cable (see [Hardware](#hardware)).
- [PlatformIO](https://platformio.org/): the [VS Code extension](https://platformio.org/install/ide?install=vscode) or the [CLI](https://docs.platformio.org/en/latest/core/installation/index.html). The commands below use the CLI; in VS Code the same actions are in the PlatformIO toolbar.
- [Git](https://git-scm.com/).

### Build and flash

1. Clone the repository:

   ```
   git clone https://github.com/micro-botica/flight-radar.git
   cd flight-radar
   ```

2. Optional, for development only: copy `firmware/include/secrets.example.h` to `firmware/include/secrets.h` and fill in `WIFI_SSID` and `WIFI_PASSWORD`. `secrets.h` is ignored by Git. When it defines `WIFI_SSID`, the board skips the first-time setup and connects to that network as long as no location profile is saved; aircraft and weather only appear after you add a profile with a postcode on `http://flightradar.local`. Without `secrets.h` the board starts the setup below. `API_KEY` in the example is not used.
3. Build the firmware:

   ```
   pio run -d firmware
   ```

4. Connect the board over USB-C and flash it:

   ```
   pio run -d firmware -t upload
   ```

   If the port does not show up or the upload does not start, hold BOOT, press RESET and release BOOT, then try again. Press RESET after flashing.
5. Watch the serial log (115200 baud):

   ```
   pio device monitor -d firmware
   ```

To try the radar without network or setup, flash the version that plays back a recording of real aircraft around Zaandam instead of fetching them:

```
pio run -d firmware -e waveshare_s3_lcd_21_fake -t upload
```

### Tests and simulator

The native tests check the Wi-Fi, setup, navigation, clock, weather, radar, aircraft and status logic on your PC. They need a C++ compiler (`g++`) on your `PATH`, for example from MSYS2 on Windows:

```
pio run -d firmware -e native
firmware/.pio/build/native/program
```

On Windows the program is `firmware\.pio\build\native\program.exe`. It prints `all tests passed` when everything is fine.

The UI also runs without the board, in the [browser preview](https://micro-botica.github.io/flight-radar/) or as a program on your PC. See [simulator/README.md](simulator/README.md).

### First-time setup

1. Without a saved Wi-Fi network the screen shows a QR code, the name of the board's own network, `Radar-XXXX`, and its password.
2. Scan the QR code with your phone, or join `Radar-XXXX` by hand with the password on the screen. The board makes a new random password every time the setup network starts.
3. The setup page opens by itself. If it does not, open `http://4.3.2.1` in the phone's browser.
4. Choose your Wi-Fi network, enter its password, then your postcode (for example `1234 AB`) and a name for this location.
5. The board connects to your Wi-Fi and shows the radar. Later you can manage locations on `http://flightradar.local` (see [Managing location profiles](#managing-location-profiles)).

### Troubleshooting

- **The build fails with `No module named 'intelhex'`:** install it into PlatformIO's own Python. `pio system info` shows its path under "Python Executable"; run `<that python> -m pip install intelhex` and build again.
- **The screen stays black after flashing:** fixed in [v0.1.0-beta2](https://github.com/micro-botica/flight-radar/releases/tag/v0.1.0-beta2). Use that version or newer, and press RESET after flashing.
- **The setup page does not open by itself:** stay connected to `Radar-XXXX`, even if the phone warns that the network has no internet, and open `http://4.3.2.1`.
- **No aircraft on the radar:** check the serial log (`pio device monitor -d firmware`). Lines starting with `Aircraft:` show how many aircraft were found or why a fetch failed. Without a location (postcode) the board does not fetch aircraft or weather. A quiet area or the night can also simply mean there are no aircraft within range.

## Releases

Finished versions are on the [releases page](https://github.com/micro-botica/flight-radar/releases). You do not need PlatformIO to install one.

| File | Use | Address |
|---|---|---|
| `flight-radar-vX.Y.Z-full.bin` | New board, or start again from scratch. Erases saved Wi-Fi and location profiles | `0x0` |
| `flight-radar-vX.Y.Z-update.bin` | Newer version on a board that already runs Flight Radar and was never updated over Wi-Fi (otherwise see [Going back to an older version](#going-back-to-an-older-version)). Keeps the settings | `0x10000` |

To install:

1. Open [esptool-js](https://espressif.github.io/esptool-js/) in Chrome or Edge.
2. Connect the board over USB-C, click **Connect** and pick the board. If it does not show up, hold BOOT, press RESET and release BOOT.
3. Choose the file, enter the address from the table and click **Program**.
4. Press RESET. A new board shows a QR code to set up Wi-Fi and your location.

A release never contains Wi-Fi details or API keys.

### Updating over Wi-Fi

From v0.4.0 on, a board can be updated without a cable. The step to v0.4.0 itself still goes over USB, with `-update.bin` as above.

1. Download `flight-radar-vX.Y.Z-update.bin` from the releases page.
2. On a phone or computer on the same network, open `http://flightradar.local/update` (or **Firmware update** at the bottom of the profile page) and enter the PIN of the board.
3. Choose the file and tap **Install**. The screen of the board shows "Nieuwe versie installeren" with the progress, then the board restarts. Wi-Fi and location profiles are kept; the browser has to log in again.
4. Leave the board plugged in for another minute. It then checks the new version.

The board has two places for a version: it runs from one and writes the new version to the other. It only switches when the file is complete, undamaged and made for this chip, so after a wrong file or a broken connection the old version just keeps running.

**Going back by itself.** A new version that came in over Wi-Fi is first on trial. It may stay when the display and the touch controller started and the main program ran for 30 seconds. Wi-Fi and internet do not count, so a router that is off does not undo an update. If the board restarts before that (a crash, or somebody pulls the plug), or the check still fails after 2 minutes, it starts the previous version again and the update page says so. A mistake that only shows later is not noticed: then go back by hand.

Developers can send a local build the same way. The upload asks for the PIN, or takes it from the environment variable `FLIGHT_RADAR_PIN`:

```
pio run -d firmware -e waveshare_s3_lcd_21_ota -t upload
```

There is no other way in over the network. The page uses plain HTTP, so somebody who can read the traffic on your Wi-Fi can see the PIN.

### Going back to an older version

**Over Wi-Fi:** install the older `-update.bin` on the update page. Versions before v0.4.0 have no update page, so after going back to one of those you need the cable for the next update.

**With the cable, after an update over Wi-Fi:** writing `-update.bin` to `0x10000` is not enough. That address is the first of the two places, while the board may be running from the second one, and then nothing seems to change. Use one of these:

| Way | What to do | Settings |
|---|---|---|
| PlatformIO | Check out the tag of the version (`git checkout vX.Y.Z`) and run `pio run -d firmware -e waveshare_s3_lcd_21 -t upload`. This also makes the board start from the first place again | Kept |
| [esptool](https://docs.espressif.com/projects/esptool/) 4 on the command line | First `esptool.py --chip esp32s3 erase_region 0xe000 0x2000`, which clears the choice of where to start, then `esptool.py --chip esp32s3 write_flash 0x10000 flight-radar-vX.Y.Z-update.bin` | Kept |
| esptool-js in the browser | Write `flight-radar-vX.Y.Z-full.bin` to `0x0` | Erased: Wi-Fi, location profiles and PIN |

The same goes for installing a newer version with the cable. The serial log shows the place the board started from: `Update: running from app0` is the first one, `app1` the second.

### Making a release

**What goes into which release.** Each release matches one or more milestones, see the [Roadmap](#roadmap). The milestone of an issue says in which release it goes, and the release issue lists the board tests that must pass first. `main` is always the next release. When a release gets its first test version (`-beta1`), a branch `release/vX.Y` is made from `main`. Only fixes for that release go into that branch, each fix is merged back into `main` as well, and the release is tagged on that branch. Work for the next release is merged into `main` right away.

Every release gets short release notes in Dutch with screenshots and a few GIFs of the screens. The images live in the repository under `docs/releases/<version>/`, not as files on the release: a release has exactly three files, `-full.bin`, `-update.bin` and `SHA256SUMS.txt`.

1. Build the native simulator ([simulator/README.md](simulator/README.md)) and make the images:

   ```
   pip install pillow
   python tools/release_media.py v0.1.0
   ```

   This runs the simulator in capture mode (`SIM_CAPTURE`) and writes one PNG per screen (radar, list, clock, weather, no aircraft, the Wi-Fi status screens and the setup QR code) and two GIFs (radar sweep, swiping between screens) to `docs/releases/v0.1.0/`. The aircraft come from the recording and the time is fixed, so the images only change when the UI changes.
2. Copy [docs/releases/TEMPLATE.md](docs/releases/TEMPLATE.md) to `docs/releases/v0.1.0/notes.md`, replace `vX.Y.Z` with the version and fill in what is new and the known issues.
3. Open a pull request with the images and the notes and merge it into the branch the release is made from: the release branch (`release/vX.Y`) if there is one, otherwise `main`. The image links in the notes point to the tag, so they only work when the images are on that branch before the tag is made. Merge the release branch back into `main` afterwards, as for every fix.
4. Create the release from the up-to-date release branch, or from `main` if there is no release branch. The notes come first, GitHub's list of merged pull requests is added below them:

   ```
   gh release create v0.1.0 --target release/v0.1 --title "Flight Radar v0.1.0" \
     --notes-file docs/releases/v0.1.0/notes.md --generate-notes
   ```

   Add `--prerelease` for a version such as `v0.2.0-beta1`. On the website works too: [Draft a new release](https://github.com/micro-botica/flight-radar/releases/new), type the tag, pick the release branch (or `main` if there is none), paste the notes, click **Generate release notes** and then **Publish release**.
5. After a few minutes the workflow has added the firmware files. To change the notes afterwards: `gh release edit v0.1.0 --notes-file docs/releases/v0.1.0/notes.md` (this replaces the whole text, so paste the generated list back in if you want to keep it).

Versions are `vMAJOR.MINOR.PATCH`: raise the last number for fixes, the middle one for new features and the first one for big changes. We stay on `v0.x` until everything works on the board. A tag such as `v0.2.0-beta1` is meant for testing; tick **Set as a pre-release** for it.

## Roadmap

We work in milestones, which you can find on the [project board](https://github.com/orgs/micro-botica/projects/1) and under [milestones](https://github.com/micro-botica/flight-radar/milestones?sort=title&direction=asc):

| Release | Milestone | Scope | Target |
|---|---|---|---|
| v0.1.0 | 00, 01 and 04 | First version on the board: Wi-Fi, setup by phone, radar, clock and weather | Released on 23 December 2026 |
| v0.2.0 (#145) | 02. Data in, 03. Radar view | Complete radar: clear messages, busy sky, estimated location, PIN for the web pages | Released on 24 December 2026 |
| v0.3.0 (#146) | 05. Interaction | Detail card, settings screen, range, brightness and night mode, attribution | 24 January 2027 |
| v0.4.0 (#219) | 05a. Updates over Wi-Fi | Install a new version without a cable, and go back by itself when it fails | 14 February 2027 |
| v0.5.0 (#220) | 05b. Startup animation | Two animations with a greeting, and a faster first picture | 7 March 2027 |
| v1.0.0 (#147) | 06. Finishing touches | The gift: enclosure, instructions, licenses and a full day of running | 28 March 2027 |
| v1.1.0 and later | 07 to 14, optional | Extras sent over Wi-Fi, starting with the route of a flight (#34) | No date |

The dates are targets, not hard deadlines: a release comes out when its tasks are done and its board tests pass. Board tests (`Tnn`) have no milestone, because one test often belongs to several releases.

## Contributing

The full working agreements are in [CONTRIBUTING.md](CONTRIBUTING.md). In short:

- Every change goes through its own branch and a pull request to `main`.
- Link your PR to an issue with `Closes #nr` in the description, so the issue moves along the board automatically.
- The other person reviews the PR before it is merged.
- Wi-Fi passwords and API keys never go into Git, only into your local `secrets.h`.

### Using @claude on GitHub

Mention `@claude` in an issue, a PR comment or a PR review. The workflow in `.github/workflows/claude.yml` runs on the Claude subscription of whoever wrote the comment.

Each of us adds our own token once:

1. Install Claude Code and run `claude setup-token`. Log in with your own Claude account (Pro or Max).
2. Copy the token that it prints.
3. In this repository go to Settings > Secrets and variables > Actions > New repository secret.
4. Name: `CLAUDE_TOKEN_MICK` (Mick) or `CLAUDE_TOKEN_MAARTEN` (Maarten). Paste the token and save.

Secrets are write-only, so neither of us can see the other's token.

## Makers

Made by **Maarten** ([@Remotev2](https://github.com/Remotev2)) and **Mick** ([@MVelden1](https://github.com/MVelden1)), with help from [Claude](https://claude.ai) by Anthropic for the setup, planning and programming.

Inspired by the [ESP32 Plane Radar](https://makerworld.com/nl/models/2872376-esp32-plane-radar-live-ads-b-on-a-round-display) project on MakerWorld.

## License

[MIT](LICENSE)

Third-party libraries, fonts and data services have their own licenses and terms. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for the notices that ship with the device and [docs/licenses.md](docs/licenses.md) for what is needed before giving the radar away or selling it.
