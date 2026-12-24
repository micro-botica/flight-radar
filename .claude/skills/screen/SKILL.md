---
name: screen
description: Build or change a screen of the round display (LVGL UI in firmware/src/ui), check it in the simulator in day and night mode and compare it with the design PNG.
---

# Screen

Use this when a task builds or changes a screen, a notice or another visible part of the UI. Talk to the user in Dutch; code, comments and docs in English.

1. **Design first.** Read the relevant section of `docs/design/stijlgids.md` and the matching PNG in `docs/design/schermen/` (its `README.md` says which file is which). The style guide wins over the issue unless the user says otherwise. Do not invent sizes or colours that are not in the guide; ask.
2. **UI rules.** Follow "UI code and the browser preview" in CLAUDE.md: no `Arduino.h` in `firmware/src/ui`, data as plain structs, new files in `UI_SOURCES` in `simulator/CMakeLists.txt`.
3. **Simulator.** Give the screen realistic mock data in `simulator/main.cpp`. If the screen has states (empty, error, night), make each one reachable in the browser preview with a button, and natively with a `SIM_...` environment variable, like the existing ones. See `simulator/README.md`.
4. **Logic apart.** Put decisions (which state, which text, positions) in a header without LVGL, with native tests in `firmware/test_native`.
5. **Day and night.** Check both. Night uses the night colours from the style guide.
6. **Compare.** Put the simulator or preview next to the PNG and list every difference you see (position, size, colour, text, missing parts) in the pull request. Say which ones are on purpose. If you could not see the screen yourself, say so and say what the user should check in the preview.
7. **Board.** What only the board can show (smoothness, flicker, sharpness, the round edge) goes into `docs/system-testing.md` and the board test task, as CLAUDE.md describes.
8. **Pull request.** The Dutch explanation says what to look at in the preview and which buttons to use.
