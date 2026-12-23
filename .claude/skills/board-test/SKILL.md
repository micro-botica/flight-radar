---
name: board-test
description: Run one board test task (Tnn, label testen-op-bord) on the real board with the user, and report the results in the task.
disable-model-invocation: true
argument-hint: "<task number or Tnn>"
---

# Board test

Run the board test task given in the arguments. Talk to the user in Dutch; write code and commands in English. Follow the board test rules in CLAUDE.md ("When a story is done, board tests and unverified work").

## 1. Prepare
- Run `git status`. If there are uncommitted changes, stop and tell the user. Remember the current branch.
- Say which version or branch is tested: the release branch for a release in testing, otherwise `main` or the branch of the pull request. Check it out.
- Read the task (`gh issue view <nr>`) and its section in `docs/system-testing.md`. List the open checks and which ones need a special build, the router or a phone.
- Skip checks that belong to a later release than the one on test (see "Releases" in CLAUDE.md); say which ones.
- Build what is needed from the repo root: `pio run -d firmware -e <env>`. Environments are in `firmware/platformio.ini`.

During the test, do not change any code. If something goes wrong (no picture, restarts, an error), stop, show the user the serial output and make an issue of it.

## 2. Flash
- Warn the user before flashing: say what goes on the board and whether Wi-Fi and profiles survive. Wait for a yes.
- `-update.bin` at 0x10000 or `pio run -d firmware -e <env> -t upload` keeps Wi-Fi and profiles. `-full.bin` at 0x0 and erasing NVS (0x9000, size 0x5000) wipe them: ask separately for that.
- Find the port with `pio device list`. Close your own serial reader first, or the port is busy.

## 3. Read the serial port
- Read without resetting the board: open it with pyserial and set `dtr=False` and `rts=False` before `open()`, 115200 baud. Log to a file in the scratchpad in the background for the length of the test.
- The log contains the Wi-Fi name, the postcode and coordinates. Never show or post those: filter lines such as `connecting to ...` and `... is at <lat>, <lon>` before quoting.
- Do not invent values. Quote only what the log shows.

## 4. Ask the user
- Ask everything at once, as a short numbered list of what to look at or do on the board, one line per check. The user answers per number.
- Keep messages short. If the user is unsure about a check, leave it open.

## 5. Report
- Tick only checks that were really seen on the board or in the log. Edit the task body with `gh issue edit <nr> --body-file`.
- Add a Dutch comment to the task: date, firmware version, what was ticked and how, what stays open and why. No SSID, postcode or coordinates.
- A new problem becomes its own issue (bug or enhancement, Dutch, milestone of the release it belongs to) and is mentioned in the task.
- At the end of the session, remove every check that was verified from `docs/system-testing.md` in one pull request (CLAUDE.md, item 5). Close the task when all its checks pass.

## 6. Clean up
- Put the normal firmware back with `pio run -d firmware -e waveshare_s3_lcd_21 -t upload` from the branch that should run, or the latest release `-update.bin` at 0x10000. If the board was ever updated over Wi-Fi (#180), use `pio run ... -t upload`: the board may then start from the second app slot, and an `-update.bin` at 0x10000 alone leaves the old version running. Say which one you used.
- Stop your serial logger and check out the branch you started on.
