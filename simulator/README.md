# Simulator

Runs the firmware UI from `firmware/src/ui` on a PC or in the browser, without the board. It uses the same LVGL version, `lv_conf.h`, theme and fonts as the firmware.

## Browser preview

Every pull request gets a preview link in a comment, built by `.github/workflows/preview.yml`:

- `main`: https://micro-botica.github.io/flight-radar/
- a pull request: https://micro-botica.github.io/flight-radar/pr-NUMBER/

Drag with the mouse to swipe. The preview is removed when the pull request is closed.

## Run it on your own computer

You need CMake, a C/C++ compiler and SDL2. LVGL is downloaded automatically.

**Windows (MSYS2, UCRT64 shell):**

```
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-SDL2
cmake -S simulator -B simulator/build -G Ninja
cmake --build simulator/build
simulator/build/simulator.exe
```

**macOS:** `brew install cmake sdl2`, then the two `cmake` commands and `simulator/build/simulator`.

**Linux:** install `cmake` and `libsdl2-dev`, then the same commands.

In CLion: open the `simulator` folder as a CMake project and run the `simulator` target.

## Aircraft data

In the browser preview the radar shows live aircraft: the page loads the adsb.lol data that `.github/workflows/live-data.yml` stores on the `live-data` branch every 10 minutes, for Zaandam or Heemskerk (buttons under the screen, Zaandam first). It reloads every 2 minutes; in between the aircraft fly on by their speed and track (`data/aircraft_motion.h`). Under the screen it says how old the data is and that it comes from adsb.lol. The "Empty sky" button shows the radar without any aircraft, so you can see the "Geen vliegtuigen in bereik" message and try "Bereik vergroten" (#82). On the native simulator, `SIM_NO_AIRCRAFT=1` does the same. The "Busy sky" button (or `SIM_BUSY_SKY=1`) shows 28 made-up aircraft that keep flying through the 40 km range, to check that the radar stays readable when it is busy (#81, `firmware/src/data/fake_busy_sky.h`).

The notices on the radar (#174, #14): the preview opens with "Vliegtuigen zoeken" until the first aircraft arrive, and shows it again for a moment after another place or "Bereik vergroten" (the simulator holds new data back for 1.5 s, like a fetch). The "Data" buttons choose what the simulated fetch delivers: "Data arrives" (normal), "Never arrives" ("Vliegtuigen zoeken", after 4 s "Dit duurt langer dan normaal") and "Postcode lookup" ("Postcode opzoeken"). "No internet", "No answer" and "Too busy" make every attempt fail for that reason: the radar empties and after the first attempt (1.5 s) shows "Geen gegevens" with the same countdown as the board (10 s, 30 s, 60 s, then every 2 min; "Too busy" 2 min and no button). "Opnieuw" starts an attempt at once ("Bezig met nieuwe poging", button disabled). "Data stops" keeps the aircraft on the radar without new data: grey after 30 s, gone after 60 s, then "Geen gegevens". "Time now", "Day (14:32)" and "Night (23:48)" choose the time: between 23:00 and 7:00 night mode is on, as on the board, unless it is switched off in the settings (#23). Natively: `SIM_DATA=searching|postcode|nointernet|noanswer|busy|stops` and `SIM_NIGHT=1`.

When live data cannot be loaded, and always in the simulator on your own computer, the radar plays back a recording of real aircraft around the center of Zaandam (adsb.lol, ODbL): 7 frames, a new one every 10 s, then it starts again. The recording is in `firmware/test_data/zaandam.json` and, as C strings, in `firmware/src/data/recording_zaandam.h`. Both are made by `python tools/record_aircraft.py`; run it again for a fresh or a busier recording (daytime has more aircraft). The same recording can run on the board with `pio run -d firmware -e waveshare_s3_lcd_21_fake -t upload`.

## Wi-Fi status screens

The status screens (`Verbinden met wifi`, `Geen wifi`, setup QR code, issue #79) run against the real `WifiManager` with a simulated router in `simulator/main.cpp`. In the browser preview the buttons `Router on` and `Router off` under the screen switch that router; `Finish setup` plays the phone part after `Instellen` was tapped. A short drop (back within 10 s) shows nothing; after that `Verbinden met wifi`, and after three failed attempts `Geen wifi`.

## Rules for UI code

- Code in `firmware/src/ui` must not include `Arduino.h` or use Arduino types such as `String`, otherwise it cannot run here.
- Screens get their data as plain structs (for example `Aircraft` from `model/aircraft.h`), so the simulator can feed them mock data.
- A new UI file is added to `UI_SOURCES` in `simulator/CMakeLists.txt`.

## Screenshot without a screen

On Linux the native build can save one frame and exit, useful for checks in CI or by Claude:

```
SDL_VIDEODRIVER=offscreen SIM_SCREENSHOT=shot.bmp SIM_FRAMES=40 simulator/build/simulator
```

Add `SIM_WIFI=off` to start with the Wi-Fi router off: after three failed attempts (about 9 s, so a high `SIM_FRAMES`) the screenshot shows `Geen wifi`. Without `SIM_WIFI` the simulated router answers at once and the radar shows; `SIM_WIFI=on` connects with the same short delay as the browser preview.

Add `SIM_NIGHT=1` to show the radar in night mode: the time is then 23:48. Only two rings, the sweep line without fans, no north arrow and a moon top left instead of the number of aircraft. Without it the PC's own time decides, so after 23:00 a screenshot shows night mode too.

Add `SIM_PROFILE_QR=1` to open the settings with the QR code to the profile page (#202). The code holds a made-up address, so scanning it opens nothing.

Add `SIM_UPDATE=1` to start with the screen "Nieuwe versie installeren" (#25), which fills up in 12 seconds.

Add `SIM_VERSION=1` to open the settings with the page "Over deze radar" (#63). The version and build date are fixed (`v0.2.0`, 24 december 2026), so pictures only change when the UI changes.

Add `SIM_SWIPE=left` (or `right`, `up`, `down`) and `SIM_FRAMES=200` to drag across the screen first, so the screenshot shows where one swipe leads.

## Images for the release notes

`SIM_CAPTURE=dir` plays a fixed script and saves every screen as `dir/<name>.bmp` and two clips as numbered frames (`dir/radar-sweep-000.bmp`, ..., one every 80 ms), then exits. It runs on a virtual clock that moves 20 ms per loop, with the recorded aircraft and a fixed time (14:32), so every run gives the same images however fast the computer is. Native only; the browser preview ignores it.

Use it through `python tools/release_media.py vX.Y.Z`, which runs the simulator without a window and turns the frames into round PNG files and GIFs under 2 MB in `docs/releases/vX.Y.Z/` (see "Making a release" in the main README). To change which screens are captured, edit `kCaptureScript` in `main.cpp`.
