# Startup animation: can the board do it?

Research for issue #148. The design is in [stijlgids.md](design/stijlgids.md), section "Opstartanimatie". This page says what we know from the code, what has to be measured on the board, and how to measure it with the test program in `firmware/bench/startup_animation/`.

Nothing here is part of the real firmware.

## Short answer

It fits and it can be drawn, with one important choice: do not draw the rings and the trail with `lv_arc` objects. Keep them in a picture in memory and redraw only the pieces that change. Whether it is smooth on the board has to be measured (task T13, #161).

| Question | Answer | Why |
|---|---|---|
| Flash | Yes | The firmware is 1.49 MB in an app slot of 6.55 MB, so about 5 MB is free. There are two equal slots, so updates over Wi-Fi stay possible with 0.5 MB of images in both. |
| 4 bit images with transparency | Yes | LVGL 8.4 reads the transparency of each palette color. Checked on a PC with the real LVGL version. |
| Same image for night | Yes | One set of pixels works with a day palette, a day palette with the lights off and a night palette. LVGL expects the palette right in front of the pixels, so the current image is copied to a buffer of 4.7 kB together with the palette. |
| Airplane turned live | Only measurable | It works and saves about 0.4 MB of images. It redraws about a quarter more pixels than ready-made images, and turning costs extra time. |
| 12 pictures a second | Only measurable | See the pixel counts below. |
| `lv_arc` | No, not a good fit | When the angle changes, LVGL redraws the box around the changed piece. When the color changes, it redraws the box of the whole ring. The trail changes color all the time. |
| Tearing | Only measurable, but possible | The panel is refreshed about 58 times a second from one picture in memory while we write in it. The bounce buffer that `display.cpp` asks for is ignored in this version of the Arduino core (2.0.17). |
| Wi-Fi during the animation | Only measurable | Scanning and connecting already run in the background. One known risk: the firmware saves all profiles to flash each time it connects, also when nothing changed. |
| Time known at startup | No, most likely not after a power cut | The board has a separate connector for a clock battery and we have none. The test program checks this. The fallback of the style guide is good enough. |
| Time to the first picture | Only measurable | The waits in our own code add up to about 2 seconds, of which 1.5 seconds is `delay(1500)` in `setup()`. That one can go. |
| Light off until the first picture | Yes | The firmware already does this. A flash before the program starts can only be seen on the board. |
| Saving the choice and the name | Yes | In the settings memory, in a namespace of its own: `ProfileStore::save()` clears its namespace each time. |
| é, ë and ï in the fonts | Yes | Both fonts contain all letters from À to ÿ. |

## Pixel counts

Counted on a PC with LVGL 8.4, the settings of the firmware and steps of 1/12 s. This is the share of the screen that has to be redrawn and copied for each picture. It says how much work there is, not how fast the board does it.

| Way of drawing | Average | Largest |
|---|---|---|
| Rings and trail in a picture, ready-made airplane | 16% | 22% |
| Same, airplane turned live | 20% | 27% |
| Rings and trail as `lv_arc` and `lv_line` | 72% | 87% |
| Sweep of "Gevonden", four lines in a picture | 13% | 16% |

The first row needs at most 17 separate areas for one picture. LVGL can remember 32; with more it redraws the whole screen.

## Running the test program

1. Connect the board and close other serial monitors.
2. In the repository folder:

   ```
   pio run -d firmware -e bench_startup -t upload
   pio device monitor -d firmware -e bench_startup
   ```

3. Watch the display. Seven tests are played twice, each with its number on the screen first. The total is about a minute and a half. After that the screen says "Klaar" and the report is printed again every 10 seconds.
4. Unplug the board for at least a minute. Watch the display while you plug it in again: does the light flash before the first picture?
5. Open the monitor again and wait for "Klaar". Copy everything from `REPORT START` to `REPORT END` and put it in #161. The report has no Wi-Fi names or passwords in it.
6. Put the real firmware back with `pio run -d firmware -t upload`. Wi-Fi and profiles are still there.

Test 6 connects with the network from `firmware/include/secrets.h`. Without that file filled in it still scans, but the report says "not connected".

### What to look at

- Does the airplane tear (a horizontal cut through it)? A slow motion video on a phone shows this best.
- Test 6: does the movement stop for a moment while it searches and connects?
- Test 7: does the picture jump, shift or flash halfway? That is the moment of saving.
- Tests 1 and 2: which airplane looks better?

### Reading the report

The first table uses fixed steps of 1/12 s, so the work is always the same. `longest` is what counts: under 83.3 ms the board keeps up, and under 60 ms there is room for Wi-Fi and the rest. `scene` is our own drawing, `lvgl` is putting the picture together and `copy` is writing it to the panel. The second table shows how many pictures the board can make when it does not wait.

## What to do with the result

- **Longest under 60 ms in tests 1 and 4:** build it as designed.
- **Between 60 and 83 ms:** use the fast memory of test 5 if that helps, otherwise make it simpler.
- **Over 83 ms:** make it simpler, in this order: two sweep lines instead of four, 80 px instead of 96 px for the airplane, a trail of 4 pieces, 10 pictures a second.
- **Test 2 as fast as test 1 and just as good to look at:** turn the airplane live and skip the images.
- **Tearing or a jumping picture:** see the point about the bounce buffer in #141 before building.

## Test images

`make_sprites.py` draws the airplane images from the same shapes as the SVG files in `docs/design/opstartanimatie/bron/`. This set has the 111 images for 0.4 to 2.7 s (416 kB) and four images for live turning (77 kB). The full animation needs about 0.5 MB.
