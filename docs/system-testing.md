# System tests

Checks that can only be done on the real board (or on a full build) and that are still open. Every feature that is added gets an entry here, with what to test, how, and the expected result.

How to use this file:

- Add a section per feature in the same pull request that adds the feature.
- Every section belongs to a board test task: an issue with the label `testen-op-bord` and a title starting with `T` and a number (`T01`, `T02`, ...), in the order to test them. Link it in the section.
- When the board is there, open the view "Testen op het bord" on the project board and work through the tasks from top to bottom. This file explains how to run each check and what to expect.
- When a check passes on the board, tick it in the test task and remove it from this file. Remove the section when all its checks are verified.
- A failing check gets a new issue. The test task stays open until the fix is merged and tested again.

## Preparation (once the board is available)

Tracked in #115 (T01).

| Check | How | Expected |
|---|---|---|
| Firmware builds | `cd firmware && pio run`, with and without `include/secrets.h` | Build succeeds both times |
| Native tests | `cd firmware && pio test -e native` (or `pio run -e native` if that is how the env is set up) | All tests pass |
| Board boots | Flash with `pio run -t upload`, then `pio device monitor` | Serial output appears, no reboot loop |
| Full release file | Write `flight-radar-vX.Y.Z-full.bin` to `0x0` with [esptool-js](https://espressif.github.io/esptool-js/), press RESET | The board boots, serial shows `Flight Radar vX.Y.Z starting` and the setup QR code appears |

## Wi-Fi manager (issues #10, #92, #94)

Tracked in #92 (T04).

Logic is covered by mock tests (#94). The checks below need a real radio and router.

| Check | How | Expected |
|---|---|---|
| Strongest known network at startup | Configure two known networks that are both in range, then reset the board | It connects to the one with the best RSSI |
| Reconnect with backoff | Switch the router off for 2 minutes, then on again. Watch serial. | Retries wait 2 s, 4 s, and so on up to 60 s. It reconnects after the router is back and the backoff resets. |
| Roaming after rescan | Connect to the weaker network, then make the stronger one available. Wait for the rescan. | It switches to the stronger network |
| Fallback to `secrets.h` | Set no networks, define `WIFI_SSID` and `WIFI_PASSWORD` | It connects with those credentials |
| Build without `secrets.h` | Remove `include/secrets.h` and build | Build succeeds and the firmware runs |
| `WifiManager::status()` | Print `status()` to serial in each situation above | State, SSID, RSSI and reconnect count match reality |
| First connect after a restart (#226) | Press RESET five times with the router on, wait for the connection each time and keep the serial log | Connected within the first attempt every time, no `connect timed out`. Every failed join logs `WiFi: join N failed after N ms, reason N (NAME)`. |
| First connect after flashing (#226) | Flash the board twice with the router on | Same as above |
| Long power off (#226) | Leave the board without power for 10 minutes, then switch it on. Compare with the RESET test. | Connected within the first attempt. Fewer failed joins than after RESET point to a session that the router still remembered. |
| Wrong password (#226) | Change the password of the profile, reset the board | Two joins per attempt (reason 15, 202 or 204), then the backoff. `Geen wifi` after three attempts, not later than before (about 50 s). With another reason, such as 2, joins repeat until the 15 s are over. |
| Lost connection (#226) | Switch the router off while connected | `WiFi: connection lost`, usually with a reason such as 200 (BEACON_TIMEOUT) |

What is known about the slow first connect (#226), from the source of Arduino core 2.0.17:

- Proven: the chip tries to join only once per `esp_wifi_connect()`. The core repeats that once after the first failure since boot, and after that never, because auto reconnect is off. Before #226 the board did nothing after a failed join until the 15 s were over. It now joins again 1 s after the chip reports a failure.
- Proven: without a BSSID the core uses `WIFI_FAST_SCAN`, so on a network with several access points the board joined the first one found, not the strongest. The first join now asks for the strongest one from our own scan. Later joins in the same attempt leave the choice open.
- Proven: a connection that came up just after the timeout was broken by the next scan. It is now kept.
- Not proven: why the join itself fails. The reason in the log decides:

| Log | Points to |
|---|---|
| Reason 2, 4, 203, 208 or 209, mostly after RESET and not after a long power off | The router still remembers the session from before the restart |
| Reason 201, or a weak dBm value with several access points in range | The choice of access point or a weak signal |
| Reason 15, 202 or 204 with the right password | The key exchange, for example by a weak signal |
| `last reason none, joined but no IP address` | The router gives no IP address in time (DHCP), not the join |
| `last reason none, not joined` | The chip reported nothing: look at the lines of the Wi-Fi library before it |

Excluded: the core does not connect by itself at startup (it only sets power save at `STA_START`), so credentials that it saved in flash cannot race with our scan. It no longer saves them. The disconnect before the scan does nothing at startup, because there is no connection yet.

Power save (modem sleep) is unchanged: it only works while the board is connected, so it is not a likely cause.

## First-time setup via phone (issues #24, #99)

The portal logic (access point name, access point password, QR payload, scan list, validation, HTML escaping, access point address and the list of connectivity check URLs) is covered by native tests. The firmware was not compiled and not run on a board, so everything below is open. Tracked in #99 (T05).

| Check | How | Expected |
|---|---|---|
| Firmware builds | `cd firmware && pio run` without `include/secrets.h` | Build succeeds (LVGL QR code enabled, `Preferences`, `WebServer`, `DNSServer` found) |
| Access point starts | Flash a board with no saved setup and no `secrets.h`. | Access point `Radar-XXXX` (last 2 MAC bytes) appears, secured with WPA2 (lock icon in the Wi-Fi list) (#196) |
| QR code, name and password | Look at the display | QR code, the text `Wi-Fi: Radar-XXXX`, `Password: ` with 8 lower case letters in two groups of four (`abcd efgh`), with space between the QR code and the text below it, and `Then open 4.3.2.1` are readable and inside the round edge (#196) |
| QR joins the network | Scan the QR with iOS and Android camera | Phone joins `Radar-XXXX` without asking for a password (#196) |
| New password every start | Reset the board, or tap `Instellen` on `Geen wifi` | The screen shows a different password, and the QR code still works (#196) |
| Portal address | Watch the serial log at start | `Setup portal: Radar-XXXX at http://4.3.2.1/, with a password` (#160). The password itself never appears in the serial log (#196) |
| Portal opens by itself | After joining, wait a few seconds | Setup page opens automatically (or a "Sign in to network" notification appears) on iOS and Android (#160). If not, browsing to `http://4.3.2.1` works. |
| Portal on Windows | Join `Radar-XXXX` from a Windows laptop | The browser opens the setup page, or Windows shows "Action needed" that opens it (#160) |
| Step 1 scan list | Open the page | Networks sorted by signal, with bars and dBm, no duplicates. While the board is still scanning the page says `Looking for Wi-Fi networks` and shows the list by itself |
| List right after "Geen wifi" | On `Geen wifi`, wait until the countdown reaches 0 and tap `Instellen` within a second. Do this three times | The list is never empty. Serial shows `Setup portal: N networks found` and no `Loop: blocked` of several seconds |
| Step 2 password | Type a password, toggle show. Also try one of 5 characters | Text and dots toggle. The short one stays at step 2 with `The password must be 8 to 63 characters.` (#237) |
| Enter key of the phone | In step 2 type the password and press Enter, Go or Done on the phone keyboard | The page goes to step 3 or stays at step 2. It never shows a postcode message there (#237) |
| Bad postcode | In step 3 enter `99 ZZ` and tap Save, on Android and iPhone | `Enter a valid postcode, like 1234 AB.` directly below the postcode, at once and still at step 3. Back shows the password and the chosen network, still filled in (#237) |
| Good postcode | Enter `9999 ZZ` with an extra space in front or in the middle, or let the phone fill it in, and tap Save | Accepted (#237) |
| Name that exists (#233) | With a profile `Thuis` on the board, tap `Instellen` on `Geen wifi` and save again with the name `Thuis` | The new profile is called `Thuis 2` on the settings screen and on the profile page. The first `Thuis` keeps its name |
| Survives reboot | Reset the board | It connects without showing the portal |
| Wrong password | Save a wrong password | After three failed attempts `Geen wifi` appears and `Instellen` opens the setup again (#79). Known gap: saving the same network again adds a second profile, and the old one with the wrong password is still tried first. Fix the password on the profile page (radar.local) instead, or erase the NVS namespace `setup`. |

Postcode refused in the board test of `v0.2.0-beta3` (#237): what was typed is not known. `9999 ZZ` itself was accepted by that code. An extra space (the field held 7 characters, so the last letter was cut off), a no-break space or invisible character, and pressing Enter in the password field (which sent the form without a postcode) all gave this message in Chromium with the old page. The new page accepts or prevents all of these. The page logic was run in desktop Chromium against the real C++ page and validation, including the page after a mistake found by the board: that one keeps network, postcode and name, and asks for the password again. On the board you normally do not see that page, because the browser finds the mistake first. Not checked: the captive portal browsers of Android and iOS.

Setup data is stored in NVS namespace `setup` as a temporary measure until the postcode lookup and profile editing land. It is saved as the first location profile (#69).

## Status screens for Wi-Fi (issue #79)

Which screen shows when (setup, `Verbinden met wifi`, `Geen wifi`), the 10 s grace period after a lost connection, the three attempts and all texts are covered by native tests (`status_logic.h`, `test_status.cpp`); `WifiManager::retryNow()` and the countdown to the next attempt by `test_wifi.cpp`. The firmware builds with `pio run`. The screens run in the browser preview against the real `WifiManager` with a simulated router (buttons `Router on`, `Router off`, `Finish setup` under the display). They have not run on the board. The Wi-Fi checks are tracked in #92 (T04), the `Instellen` button in #99 (T05). `Locatie geschat` is built with the IP location, see "Location via IP" (issue #71).

| Check | How | Expected |
|---|---|---|
| Connecting at boot | Reset the board with the router on | `Verbinden met wifi` with the network name and a turning blue arc, then the radar by itself once connected |
| Turning arc is smooth | Watch the connecting screen | The arc turns evenly (one turn in about 1.6 s), no stutter or flicker of the texts |
| Long drop | Switch the router off for 2 minutes | After 10 s `Verbinden met wifi` with `Poging 2 van 3` or `3 van 3`, then `Geen wifi` with the network name, a countdown to the next attempt and `Laatst verbonden om HH:MM` |
| No flashing between screens | Keep the router off and watch `Geen wifi` for a few minutes | It stays on `Geen wifi`; during an attempt the text reads `Bezig met een nieuwe poging.` |
| Back by itself | Switch the router on again while `Geen wifi` shows | The screen disappears by itself within the next attempt (at most 60 s) |
| Instellen | Tap `Instellen` on `Geen wifi` | The setup QR code appears and access point `Radar-XXXX` starts. The network list on the phone is not empty (a background scan of the Wi-Fi manager may still be running at that moment). After saving on the phone `Verbinden met wifi` shows with `Poging 1 van 3` (not `Geen wifi` with the old network), then the board connects to the new network. |
| Touch targets | Tap the two buttons near their edges | Both react, 140 x 48 px each |

Known gap: once `Instellen` is open there is no way back to `Geen wifi` without finishing the setup or a reset.

## Location profiles (issue #69)

Not built or run yet. Needs the board and `pio run`. Tracked in #116 (T06).

| Check | How | Expected |
|---|---|---|
| Build | Run `pio run` | Build succeeds with `profile_store` and `profile.h` |
| Persistence | Save two profiles, reset the board | Both profiles are loaded from NVS with all fields |
| Manual switch | Call `setActive()` on another profile | Change callback fires once. It stays until the Wi-Fi network changes. |
| No profiles | Erase NVS and boot | `secrets.h` fallback connects, no crash |
| No flash write on reconnect (#141) | With profile A active, switch the router off and on (or walk out of range and back) so the board reconnects to A's network | Serial shows no `Profiles: saved` line and the picture does not jump. Switching to profile B shows `Profiles: saved, active <B>` once. |

Since #141 the active profile is only written to flash when the stored index really changes. The decision (`profilecore::activeChange()` in `data/profile_core.h`) is covered by native tests in `test_profile.cpp`; the firmware builds with `pio run`. Not run on the board.

## Profile web page (issue #78)

Not built or run yet: no `pio run` and no board were available. Needs the board, a Wi-Fi network and a phone. Tracked in #117 (T07).

| Check | How | Expected |
|---|---|---|
| Build | `cd firmware && pio run` | Build succeeds with `profile_web` (WebServer, ESPmDNS) |
| Overview | Add two profiles | Each card shows name, postcode, range and Wi-Fi name. The active one is marked. |
| Add | Tap Add profile, fill in, save | Profile appears. A bad postcode, empty name or invalid range shows an error. |
| Spaces in the postcode | Edit a profile and put an extra space in front of the postcode, save | Saved, and shown as `1234 AB` without the extra space (#237) |
| Edit | Edit a profile, leave the password empty | Changes are saved and the old password is kept. The password is never shown in the page. |
| Delete | Tap Delete on an inactive profile, confirm | Confirmation page first. Profile is gone after confirming. |
| Name that exists (#233) | Add a profile with the name of another one, once with other capitals (`thuis`) | It is saved with a number: `Thuis 2`, then `thuis 3` |
| Name stays (#233) | Open `Thuis 2`, change only the range and save. Reset the board | Both names are unchanged. Profiles that already had the same name before this version also keep it until you rename one |
| Active cannot be deleted | Look at the active card, then open `/delete?i=<active index>` by hand | No Delete button. The manual URL redirects with an error and nothing is removed. |
| New network | Add a profile with the SSID of another network | Wi-Fi manager knows it without a reboot |
| Persistence | Reset the board | Profiles are still there |

The rule for names that exist (`profilecore::storedName()`), including names of 24 bytes and accented letters, is covered by native tests in `test_profile.cpp`. `ProfileStore` applies it in `add()` and `update()`, so it holds for this page and for the first-time setup.

Since issue #200 every page first asks for the PIN, see the next section.

## PIN for the web pages (issue #200)

The PIN format, random PINs and session tokens, the limit on wrong attempts, the table of logged-in browsers, the cookie and the PIN text on the clock are covered by native tests (`test_webpin.cpp`, `test_clock.cpp`). The firmware builds with `pio run`. Not run on the board yet. Needs the board on Wi-Fi and a phone and a PC on the same network. Tracked in #117 (T07).

| Check | How | Expected |
|---|---|---|
| Page asks for the PIN | Open `http://flightradar.local` on a phone that never logged in | PIN page instead of the profiles. `/edit`, `/delete?i=1` and a POST to `/save` or `/activate` also land on the PIN page and change nothing. |
| Remembered | Close the browser, open the page again; also after a few hours | No PIN asked again. A second phone or browser does have to enter it. |
| Wrong PIN | Type a wrong PIN | "That PIN is not right." |
| Log out | Tap Log out at the bottom of the overview | PIN page. Going back to `/` asks for the PIN again. |
| Restart | Reset the board, reload the page on a logged-in phone | PIN is asked again (logins are kept in RAM only). |
| Cookie | In a PC browser open the developer tools, Application or Storage, Cookies | Cookie `frsession` with HttpOnly and SameSite Strict, expires after 30 days. |

Choices: logins live in RAM, at most four browsers at once (a fifth login replaces the oldest), 30 days or until the board restarts. One counter for wrong PINs for all browsers, so switching phones gives no extra tries. The PIN is shown on the clock until the settings screen (#58) exists; it then moves there. Not covered: the page runs over plain HTTP on the home network, so someone who can read the Wi-Fi traffic could copy the cookie.

### Choosing your own PIN (issue #238)

The rules for the new PIN, the check of the current PIN with the shared limit on wrong attempts, and ending all logins are covered by native tests (`test_webpin.cpp`). The firmware builds with `pio run`. The page, the storage in NVS and the cookies have not run on the board. Tracked in #117 (T07).

| Check | How | Expected |
|---|---|---|
| Change | Log in, tap Change PIN at the bottom of the overview, enter the current PIN and a new one twice | "PIN changed." on the overview, without logging in again |
| Works at once | Hold a finger on the clock. Log in on another browser | The clock shows the new PIN. The new PIN works, the old one gives "That PIN is not right." |
| Other browsers | Log in on two browsers, change the PIN in one, reload the other | The other one asks for the PIN |
| Restart | Reset the board, hold a finger on the clock | Still the new PIN |
| Refused | Try 000000, 123456, 654321, five digits, and two different PINs | A message on an empty form each time. The old PIN still works |
| Wrong current PIN | Enter a wrong current PIN five times with a good new PIN | "The current PIN is not right.", after the fifth "Too many wrong PINs." with the seconds left. The login page on another browser shows the same wait |
| Not logged in | Open `/pin` in a private window | The PIN page to log in, no form to change it |
| Stays secret | Watch the serial log and the address bar during a change | `Web PIN: PIN changed, other browsers logged out`, no digits. No digits in the address either |

Choices: the form asks for the current PIN, because a login lasts 30 days and a phone that lies around or a copied cookie should not be enough to take over the PIN. Who is at home can always read it on the clock. Wrong ones count for the same limit as the login page. The browser that changed the PIN gets a new cookie, so a copy of the old one stops working too. Other sites cannot send the form: the session cookie is `SameSite=Strict`, as for the other actions, and they do not know the current PIN. Not covered, as for the login page: over plain HTTP someone who can read the Wi-Fi traffic can read the PIN, so it should not be a code that is used elsewhere.

## Firmware update over Wi-Fi (issue #25)

Built with `pio run`; the file checks and the health check are covered by native tests (`test_ota.cpp`), the upload script was run against a mock server on a PC. Nothing ran on the board yet. Needs the board on Wi-Fi, a phone or PC on the same network and two release files (or two local builds with a different `FW_VERSION`). The board must first get a version with this feature over USB. Tracked in #178 (T14).

| Check | How | Expected |
|---|---|---|
| Update from a release | Open `http://flightradar.local/update`, choose the `-update.bin` of a newer release, tap **Install**. Keep the serial log | The page shows the progress. Serial: `OTA: receiving ... bytes for app1`, a line per 10 %, `lowest free heap`, `bytes written`, then `Flight Radar <new> starting` and `Update: running from app1, new version on trial`. After about 30 s `Update: this version works, approved`. Profiles, Wi-Fi and PIN are kept |
| Second update | Update once more | The same, now `for app0` and `running from app0` |
| Picture during an update | Watch the display while a file is sent, with the range at 80 km | "Nieuwe versie installeren" with a ring that fills up. Writing to flash holds up the memory of the picture, so it may shift or flicker for a moment. Write down how bad it is, and that the picture is right again after the restart and after a refused file |
| Memory | The `OTA: free heap` and `lowest free heap` lines of an update at 80 km | Never below about 20,000 bytes, no restart during the update |
| PIN | Open `/update` in a private window. Then, without a login: `curl -i -H "Content-Type: application/octet-stream" --data-binary @firmware.bin http://flightradar.local/update` | The page goes to the PIN page. curl gets `401` or a closed connection at once, serial shows `OTA: upload without login refused` and no `receiving`. The screen does not change |
| Wrong files | Upload the `-full.bin`, `SHA256SUMS.txt`, and an `-update.bin` with the last part cut off or a byte changed in the middle | A clear message on the page each time, the radar comes back, no restart. After RESET still the old version |
| Interrupted upload | Close the page halfway. Again, now switch off the Wi-Fi of the phone halfway. Again, now pull the plug of the board halfway | The radar is back at once, or after 15 s without Wi-Fi on the phone. Always still the old version, and a new upload works |
| A version that crashes | Build with `abort();` right after `updateguard::begin();` in `setup()` and install it over Wi-Fi | One failed start, then the previous version by itself. Serial: `Update: the last update was undone`. The update page says that the last update did not work |
| A version that hangs | Build with `for (;;) delay(1000);` at the start of `loop()` and install it over Wi-Fi | After 2 minutes `Update: this version does not work, going back to the previous one` and the previous version starts |
| No Wi-Fi after an update | Install a good version and switch the router off as soon as the board restarts | `Update: this version works, approved` all the same, and the new version stays |
| Upload while on trial | Upload again within 30 s after an update | "The board is still checking the version it just got", and not "The connection was lost" |
| PlatformIO over Wi-Fi | `pio run -d firmware -e waveshare_s3_lcd_21_ota -t upload` from a PC on the same network, once with a wrong PIN | Asks for the PIN, installs, the board restarts with the new build. A wrong PIN installs nothing. If `flightradar.local` does not resolve, set `FLIGHT_RADAR_HOST` to the IP address |
| Not during setup | Start the setup (QR code) from "Geen wifi" and open the update page if it can still be reached | Uploads are refused with "Finish the setup on the board first" |
| Back with the cable | After one update over Wi-Fi (`running from app1`): `erase_region` and `write_flash` with esptool as in the README. Again after another update over Wi-Fi, now with `pio run ... -t upload` | The version from the cable starts, `Update: running from app0`. Wi-Fi, profiles and PIN are kept |

What is known about going back by itself, from the files of Arduino core 2.0.17 (not from the board):

- Proven: rollback is on. `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` is set in the prebuilt configuration, and the code of the prebuilt `bootloader_qio_80m.elf` does it: a new version (state 0) becomes "on trial" (state 1) at its first start, and one that is still on trial at the next start becomes "aborted" (state 4) and is skipped.
- Proven: the bootloader in the `-full.bin` of v0.1.0 and v0.2.0 is byte for byte the one of this build. Boards that got one of those, or a local build over USB, have it. A `-update.bin` and an update over Wi-Fi never replace the bootloader. A board with a bootloader from something else needs `-full.bin` or `pio run ... -t upload` once.
- Proven: the core approves every new version before `setup()`, unless the app defines `verifyRollbackLater()`. `update_guard.cpp` does, so without that file a crash in `setup()` would not be undone.
- Not proven: all of it on the real board. That is what the checks above are for.

Limits: somebody on the network without the PIN can still keep the board busy with an unfinished form request to any page, because the core reads a form before our code runs. That is not new and cannot install anything. A version that passes the check and fails later stays. Older versions (before v0.4.0) approve themselves, so they are never undone. Any app for the ESP32-S3 is accepted, also one that is not Flight Radar: the file has no mark to see the difference. Whether touch really works is not part of the check, only that its reset worked, because the controller sleeps between touches.

Choices: the PIN is checked when the headers of the upload are in, before the body is read. Another site cannot send an upload: the session cookie is `SameSite=Strict`, as for the other actions. ArduinoOTA is not used, so there is no second way in with its own password; PlatformIO uses the page. The file is the plain body of the request and not a form, because the form reader of the core waits forever for a sender that went silent.

## Postcode lookup (issue #70)

The request path and the parsing of the PDOK answer are covered by native tests (`geocoder_core.h`). `geocoder.cpp` and its use in `profile_web.cpp` and `main.cpp` were not compiled or run: no `pio` and no board or network were available. Tracked in #109 (T08).

| Check | How | Expected |
|---|---|---|
| Build | `cd firmware && pio run` | Build succeeds with `geocoder` (HTTPClient, WiFiClientSecure) |
| Native tests | `cd firmware && pio run -e native && .pio/build/native/program` | All tests pass, including the geocoder |
| Lookup on save | Add a profile on the web page with a real postcode, for example `1012 AB` | Profile saves. Serial or later screens show lat about 52.37 and lon about 4.89. |
| Stored once | Edit the profile without changing the postcode, check the serial log | No new HTTPS request, coordinates stay the same after a reboot |
| Changed postcode | Change the postcode and save | Coordinates update |
| Invalid postcode | Save `ABCD 12` | Form shows the postcode format error |
| No internet | Block internet on the router, then save | Form shows "Could not look up the postcode. Try again later." |
| Setup portal | Finish first-time setup, wait for Wi-Fi | Serial shows `Profile 0: <postcode> is at ...` within 30 s and the coordinates survive a reboot |
| TLS | Check the request works to `api.pdok.nl` | Works with `setInsecure()`. Decide later whether to pin a certificate. |

## Location via IP (issue #71)

While the active profile has no coordinates (no postcode, or the postcode lookup failed), the radar and the weather use a rough location from the public IP address of the network. The service is FreeIPAPI (`https://free.freeipapi.com/api/v1/json/`, no key, HTTPS, 60 requests per minute). The board asks once per Wi-Fi connection and only while it is needed, retries a failure after 5 minutes, and never writes the estimate into a profile. As soon as the postcode has coordinates, those are used again.

On the radar the estimated location shows as "Locatie geschat" (design artboard 7e, `docs/design/schermen/status-locatie-geschat.png`): a yellow pill with a pin at the place of "40 km" (that ring label is hidden), the home point in yellow with a 46 px ring, and for 20 seconds a card under the home point with why (`Postcode niet gevonden`, `Geen postcode ingesteld` or `Postcode nog niet opgezocht`) and "Positie via internet, tot ca. 5 km nauwkeurig. Pas de postcode aan op je telefoon." Tapping the pill shows the card again. Only one notice shows under the home point at a time (style guide v6, "Meldingen op de radar"): "Geen gegevens" and "Vliegtuigen zoeken" go before the card, the card goes before "Geen vliegtuigen in bereik".

Parsing the answer, when to ask, the choice between profile and estimate, the card title, the ring labels and when the card shows are covered by native tests (`ip_location_core.h`, `radar_logic.h`, `test_location.cpp`). The firmware builds with `pio run`. The screen was checked in the browser preview with the "Location estimated" button, not on the board. Tracked in #109 (T08).

| Check | How | Expected |
|---|---|---|
| Estimate without postcode | Use a profile without a postcode (or with the secrets.h fallback and no profile), reboot with Wi-Fi | Serial shows `IP location: about 52.xx, 4.xx (estimated)` once after connecting. The radar shows aircraft around that point, the weather screen shows weather, the radar shows "Locatie geschat" and the card "Geen postcode ingesteld" for 20 s |
| Unknown postcode | Set a postcode that PDOK does not know, reboot | Same as above, card title "Postcode niet gevonden" |
| Postcode wins | Fix the postcode on the profile page | Within 30 s the coordinates are found, the pill and yellow home point disappear and the radar centers on the postcode |
| Profile untouched | After the steps above, open the profile page | The profile shows only what was entered; no coordinates from the IP estimate were saved |
| Once per connection | Watch the serial log for 15 minutes with the estimate in use | Only one `IP location` line per Wi-Fi connection |
| No internet | Block internet on the router at boot | `IP location: failed, will retry`, a new try after 5 minutes, no "Locatie geschat" until an estimate arrives |
| Tap the pill | Wait until the card is gone, tap the pill | The card shows again for 20 s; swipes that start on the pill still work |
| Accuracy | Compare the estimated point with where the board really is | Within a few km in most cases. If it is often much further off, note it in the task: the text "tot ca. 5 km nauwkeurig" may need to change |

## UI theme and fonts (issue #76, style guide version 2)

The theme and fonts compile on a PC against LVGL 8.4 with the project's `lv_conf.h`, but they have not been built with `pio run` or shown on the board. Tracked in #102 (T02).

| Check | How | Expected |
|---|---|---|
| Firmware builds with the fonts | `cd firmware && pio run` | Build succeeds, flash size stays well below 16 MB |
| Colors match the style guide | Fill test squares with the day colors and compare with the style guide on the display | Colors look the same as in the design |
| Radar radius | Draw the four rings from `kRingRadius` around (240, 240) | Outer ring at 180 px, inner rings 1 px and outer ring 2 px, all in Line strong |
| Ring labels | Look at the radar screen | "20", "30" and "40 km" centered under the north arrow, each just inside its ring, in a dark box that hides the ring line behind it (style guide v3) |

## Screen navigation (issue #77)

The navigation rules are covered by native tests (`navigation_logic.h`). `ui/navigation.cpp` has not been compiled or run: LVGL and the board were not available. Tracked in #104 (T03).

| Check | How | Expected |
|---|---|---|
| Firmware builds | `cd firmware && pio run` | Build succeeds |
| Horizontal swipe | Swipe left and right on each screen | Radar, clock and weather follow each other, the screen follows the finger (see Swipe follows the finger). Past the first and last screen it only gives a little and springs back. |
| Page dots | Look at the bottom while switching, tap each dot | The active dot is a white pill, the others small grey dots. Tapping a dot slides to that screen. Touch targets are 48 x 48 px. |
| Vertical swipe | On the radar swipe up, then down, then down again, then up | Up opens the list, down returns. Down opens settings, up returns. On clock and weather a swipe down opens settings too (#58) and a swipe up does nothing. |
| Dots hidden | Open the list and settings | No page dots on those screens |
| Status layer | Call `navShowStatus(true)` from `main.cpp` temporarily | A full-screen layer covers screen and dots, and swipes and dot taps do nothing. `navShowStatus(false)` brings the screen back. |
| Swipe reliability | Swipe quickly and from different spots | Gestures are recognised reliably and do not trigger on taps |

## Swipe follows the finger (issues #191 and #188)

Radar, clock and weather are now pages side by side on one LVGL screen. While the finger is down the pages move with it; on release they settle on a page in about 200 ms. The decision rules are covered by native tests (`navigation_logic.h`, `test_navigation.cpp`): a drag only starts after 10 px of mostly sideways movement (otherwise it stays a tap or an up/down swipe), the strip moves at a third of the speed past the first and last page, on release it goes on when dragged further than a third of the display (160 px) or flicked faster than 400 px/s in the drag direction (at least 20 px), and springs back otherwise; a flick against the drag direction also springs back. The white pill of the page dots slides between the dots with the strip, also when a dot is tapped. The firmware builds with `pio run`; the simulator was not built locally, so the behaviour is first checked in the browser preview of the pull request. Smoothness can only be judged on the board: moving a page redraws the whole display every touch sample (about every 30 ms), which is the kind of load that made the picture shift in #173. Tracked in #104 (T03).

| Check | How | Expected |
|---|---|---|
| Follows the finger | Put a finger on the radar and drag slowly to the left and back, without letting go | The radar and the clock move with the finger; back at the start only the radar shows |
| Goes on or springs back | Drag about a quarter of the display and let go; then drag about half and let go | A quarter springs back to the same screen, half goes on to the next |
| Quick flick | Flick quickly over a short distance | Goes on to the next screen |
| Pill slides along | Watch the page dots while dragging and when tapping a dot | The white pill slides between the dots with the finger, and in a short animation after a tap |
| Smooth on the board | Drag between radar, clock and weather, also with many aircraft on the radar | The movement keeps up with the finger without clear stutter, and the picture does not shift sideways or show stripes (#173). If it stutters, note on which screen and how many aircraft were shown. |
| Taps and up/down swipes | Tap an aircraft icon and the range button, swipe up and down on the radar, start a sideways drag on an icon | Taps and up/down swipes work as before; a sideways drag that starts on an icon moves the pages and does not count as a tap |
| Notices on the radar | While "Geen gegevens", "Geen vliegtuigen in bereik" or "Locatie geschat" shows: drag sideways, also starting on the button or the pill, then tap the button | The notice moves along with the radar; the drag does not press the button, and a plain tap on it still works |
| PIN on the clock | Hold a finger still on an empty part of the clock for about a second | The PIN shows, as before; a swipe does not show it |

## Radar background (issue #16)

The firmware builds with `pio run` and the ring labels are covered by native tests (`radar_logic.h`). The screen itself has only been checked in the browser preview, not on the board. Tracked in #102 (T02).

| Check | How | Expected |
|---|---|---|
| Rings | Open the radar screen | Four rings at 45, 90, 135 and 180 px around the center. Inner rings 1 px, outer ring 2 px, all in Line strong. They look round, without jagged edges. |
| Ring labels | Look just left of the north axis | "20", "30" and "40 km" in grey, right aligned just left of the center line. The inner ring has no label. |
| Labels follow the range | Set the range of the active profile to 20 and 80 km on the profile web page | Labels change to "10, 15, 20 km" and "40, 60, 80 km" |
| North indicator | Look at the top of the screen | White "N" with a small accent triangle below it, pointing up, centered on the screen |
| Home point | Look at the center | White dot with an accent ring around it |
| Swipes still work | Swipe on the radar, also starting on a ring or label | Swipes work as before (see Screen navigation) |

## Radar sweep (issue #18)

The sweep math is covered by native tests (`sweep_logic.h`): angle from the clock at 6 s and 14 s per revolution, the clock wrapping around, LVGL angles, fan opacity, and the area that is redrawn per step (the slice from the tail of the old fan to the new line, across north, at night only the line, and the whole disc after a long pause). The firmware builds with `pio run`; the drawing itself is only checked in the browser preview. Night mode is not switched on anywhere yet: the sweep follows `radarSetLabelMode(RadarLabelMode::Night)`, so the night check can only be done once night mode exists. Tracked in #102 (T02).

| Check | How | Expected |
|---|---|---|
| Sweep in the day | Open the radar screen | A 2 px accent line turns clockwise from the center to the outer ring, one revolution in 6 s (time it with a stopwatch over 5 turns: 30 s). Behind the line a faint accent fan of 30 degrees and a slightly brighter one of 12 degrees. |
| Draw order | Watch the line pass the ring labels, aircraft and callsigns | The line and fans pass under the ring labels, aircraft, callsigns and the N; the rings stay visible through the fans |
| Smooth | Watch for a minute | The line turns evenly, without jumps, stalls or leftover streaks of the old fan |
| Speed with traffic | 20 or more aircraft in range (80 km range at a busy time) | The sweep stays smooth and aircraft updates and swipes are not slowed down. If it stutters, note the number of aircraft. |
| Night | Between 23:00 and 7:00, with night mode on (#23) | Only the line, in `#1D3A4A`, no fans, one revolution in 14 s |
| Other screens | Swipe to the clock and back | The clock and weather screens are not slowed down; the sweep continues where it should be when you return |

## Aircraft on the radar (issues #17 and #22)

The placement rules are covered by native tests (`radarPlaceAircraft()` in `radar_logic.h`): callsign left or right of the icon, at most 4 callsigns (3 at night), a callsign that moves to the other side of its icon when its own side touches a ring label, the home point, another callsign or another icon or leaves the round screen, its place passed on to the next aircraft when both sides are taken, callsigns that keep their aircraft and side between updates, aircraft on the ground left out, icon size with and without a callsign, and the range. The altitude bands are tested in `altitude_band.h`. The firmware builds with `pio run`; the screen code is only checked in the browser preview, with mock aircraft from `simulator/main.cpp`. On the board the aircraft come from the fetch in #11 (see "Aircraft fetch"). Tracked in #102 (T02).

| Check | How | Expected |
|---|---|---|
| Icons and colors | Look at the radar with a few aircraft in range | Each aircraft points in its direction of flight and has the color of its altitude band (orange, yellow, green, blue, purple from low to high) |
| Callsigns | Same | Up to 4 aircraft show their callsign, nearest first. Each callsign is 16 px next to the icon, on the left for icons at x = 320 or further right. When that side would cover something or leave the screen, the callsign sits on the other side; when both sides are taken, the place goes to the next aircraft. Labeled icons are slightly bigger (26 px) than the others (22 px). |
| No overlap | Wait for a busy moment, or use the 80 km range | No callsign covers a ring label, the home point, another callsign or another icon, and none is cut off by the round edge |
| Stable callsigns | Watch the radar for a few minutes | Callsigns stay with the same aircraft and on the same side; they only move when something gets in the way |
| Speed | 60 or more aircraft at the 80 km range | The radar stays smooth; note the frame time if it stutters |

## Busy radar (issue #81)

With 20 or more aircraft the radar stays readable: at most 4 callsigns by day (3 at night), for the nearest aircraft whose callsign fits; a callsign that would touch a ring label, the home point, another callsign or any icon is not shown and its place goes to the next aircraft. The rules were already in `radarPlaceAircraft()` (#17, #22, #140); the night count (`kRadarMaxLabelsNight`, 3) is used while night mode is on (#23). Icons stay tappable: callsigns and the other layers above the icons do not take touches, and where two 48 x 48 touch areas overlap the nearer aircraft is on top. To keep the redraws small (#173), an update only redraws an icon that moved, turned or changed color or size, and a callsign keeps its label object, so a callsign is only redrawn when its text, place or visibility changes.

A made-up busy sky (`data/fake_busy_sky.h`, 28 aircraft that keep flying through the 40 km range) is shown by the "Busy sky" button in the browser preview, by `SIM_BUSY_SKY=1` on the native simulator and on the board by the build `pio run -d firmware -e waveshare_s3_lcd_21_busy -t upload`. Native tests (`test_radar.cpp`) run the placement on that sky at many moments, by day, with the callsigns of the previous update and at night: always 20 or more aircraft on the radar, at most 4 (3) callsigns, none touching a ring label, the home point, another callsign or any icon, none past the round edge. The label reuse (`radarAssignLabelSlots()`) is tested too. All three board builds build with `pio run`; the screen was only checked in the browser preview, not on the board. Tracked in #102 (T02).

| Check | How | Expected |
|---|---|---|
| Busy radar | Flash `waveshare_s3_lcd_21_busy` and watch the radar for a minute | 28 aircraft, at most 4 callsigns, no callsign touches another callsign, an icon, a ring label or the home point |
| Smooth when busy | Same | The sweep stays smooth and the aircraft move once a second without flicker; callsigns that stay do not flash |
| Tap on a busy radar | Same: tap and swipe on icons, also where two icons are close | Swipes work from every icon; nothing on the radar blocks the touch (the detail card itself comes with #20) |

## No aircraft in range (issue #82)

When aircraft data has arrived but none of it is on the radar, the radar shows "Geen vliegtuigen in bereik", the line "Binnen 40 km is het stil" (with the current range) and a "Bereik vergroten" button (style guide, screen "Geen vliegtuigen in bereik", `docs/design/schermen/status-geen-vliegtuigen.png`). Before the first data arrives the radar shows "Vliegtuigen zoeken" instead (issue #174, see below). The button steps the range up one step, 20 to 40 to 80 km, and is hidden at 80 km. There is no range setting yet (#21), so the larger range only lasts for this session: it is not saved, and switching to another location profile goes back to that profile's range. After the tap the message disappears until the next list for the new range arrives, which is fetched at once.

The rules are covered by native tests in `radar_logic.h`: when the message shows (`radarShowsNoAircraft()`), the count of aircraft on the radar (`radarCountAircraft()`, aircraft on the ground and without a position left out), the next range (`radarNextRangeKm()`) and the line with the range. The firmware builds with `pio run`; the screen was checked in the browser preview with the "Empty sky" button, not on the board. Tracked in #102 (T02).

| Check | How | Expected |
|---|---|---|
| Message | Use a location profile where nothing flies within the range (or wait for a quiet night), with Wi-Fi connected | Under the home point: "Geen vliegtuigen in bereik" in white, "Binnen 40 km is het stil" in grey below it, and a "Bereik vergroten" pill. The sweep keeps turning; the rings and sweep do not run through the text. |
| Bigger range | Tap "Bereik vergroten" | The ring labels change to the next range (40 to 80 km). Serial shows `Range: 80 km for this session`. The message gives way to "Vliegtuigen zoeken" at once and comes back with "Binnen 80 km is het stil" only if there is still nothing in range. At 80 km the button is gone. |
| Message goes away | Wait until an aircraft enters the range | The message disappears and the aircraft shows as usual |
| Swipes | Start a swipe on the message or the button | The swipe works as anywhere else on the radar; a plain tap on the button changes the range |
| Back to the profile range | Switch to another location profile | The radar uses that profile's range again |
| Other range in the profile | Change the range of the active profile on the web page | The old aircraft go at once, then the aircraft of the new range appear. Never "Binnen 80 km is het stil" before the new list is in |

## Radar notices and "Vliegtuigen zoeken" (issue #174)

The notices under the home point are one component (`ui/radar_notice.cpp`): a panel of 280 x 122 px in the background color over the rings and the sweep, a title, a second line, and a button or the line with a moving aircraft (style guide v6, "Meldingen op de radar", `docs/design/schermen/status-zoeken.png` and `status-zoeken-nacht.png`). "Geen vliegtuigen in bereik" (7d) and "Geen gegevens" (7g, see "Geen gegevens on the radar (issue #14)" below) use it too.

While there is no aircraft data for the current place and range and no aircraft are on the radar, the radar shows "Vliegtuigen zoeken" with "Binnen 40 km" (the range), "Postcode opzoeken" while the postcode of the active profile is being looked up, or "Dit duurt langer dan normaal" after 4 s of waiting. Under it a small aircraft moves along a line, one step per 125 ms (night: 250 ms). It appears at once and stays at least 1 s, so it does not flash; aircraft that arrive meanwhile wait until then. Another place or "Bereik vergroten" empties the radar at once and starts over. Only one notice shows at a time, in the order 7g, 7f, the "Locatie geschat" card, 7d.

The rules are covered by native tests (`radar_notice_logic.h` in `test_radar.cpp`): the order of the notices, the 1 s and 4 s timing (also over the wrap of the millisecond counter), the texts, the count that is unknown during 7f and 7g, and the 20 + 2 steps of the aircraft with its tail. The firmware builds with `pio run`; how it looks is checked in the browser preview (buttons "Data arrives", "Never arrives", "Postcode lookup" and "Day" / "Night"). Not checked on the board: whether the aircraft moves smoothly (each step redraws a strip of about 75 x 32 px) and the timing with a real fetch. Tracked in #137 (T11).

| Check | How | Expected |
|---|---|---|
| At startup | Restart the board with Wi-Fi in range | After connecting, "Vliegtuigen zoeken" with "Binnen 40 km" under the home point and a small white aircraft moving left to right along a thin line, with a short blue tail. The sweep keeps turning. Top left only a grey aircraft icon. When the first aircraft arrive the notice goes and the aircraft and the count show. |
| No flash | Watch the radar when the data comes quickly (shortly after the first fetch) | The notice stays at least about a second; it never blinks on and off |
| Smooth | Watch the moving aircraft for a few rounds | It moves in even steps, about 2.75 s per round, without stutter, and the sweep does not slow down |
| Bigger range | Tap "Bereik vergroten" on "Geen vliegtuigen in bereik" | The radar shows "Vliegtuigen zoeken" with "Binnen 80 km" for a moment, then the aircraft or "Geen vliegtuigen in bereik" with 80 km |
| Postcode | Set up a new profile with a postcode and watch the radar after connecting | "Vliegtuigen zoeken" with "Postcode opzoeken" until the postcode is found |
| Night | Between 23:00 and 7:00, with night mode on (#23) | The same notice in the night colors: black panel, grey title and aircraft, grey tail, moving half as fast |

## Edge info on the radar (issue #80)

Top left on the radar shows the number of aircraft on the radar: a 16 px aircraft icon and the number, centered together in a 60 x 24 px box at (65, 83). Top right shows the time ("14:32") in a 60 x 24 px box at (355, 83). Both are Space Grotesk 500 20 px in Tekst 2 (style guide, "Radarscherm"). The count is the number of aircraft drawn on the radar, so aircraft on the ground are not counted; while it is not known (before the first data for the current place and range, while "Vliegtuigen zoeken" shows and during "Geen gegevens") only the icon shows, in grey (Gedempt, style guide v6), and "99+" above 99. The time comes from the same data as the clock screen and reads "--:--" until the time is known. At night (`radarSetLabelMode(RadarLabelMode::Night)`) a moon replaces the icon and the number, and the time is in the night text color. Night mode is not switched on anywhere yet, so the moon can only be checked once night mode exists (natively with `SIM_NIGHT=1`). The labels are only redrawn when their text changes: the time once a minute, the count when the number changes.

The text and layout rules are covered by native tests (`radar_edge_logic.h` in `test_radar.cpp`): the count text (empty while unknown, the number, "99+"), icon and number centered together in the box, the moon centered alone, the vertical centering and the time text. The firmware builds with `pio run`; how it looks is checked in the browser preview and on the board. Tracked in #102 (T02).

| Check | How | Expected |
|---|---|---|
| Count | Look at the radar with a few aircraft in range | Top left an aircraft icon pointing up and the number of aircraft on the radar, light grey, centered under the edge of the screen, well inside the round edge |
| Same as the clock | Compare the count with the button on the clock screen | The radar shows the same number as `X in de buurt` |
| Before data | Restart the board and watch the radar | Only a grey aircraft icon until the first aircraft data arrives, then the light grey icon and the number. The time reads "--:--" until the time is known. |
| Time | Look at the radar | Top right the time, the same as on the clock screen; it changes with the minute, without flicker elsewhere on the radar |
| Night | Between 23:00 and 7:00, with night mode on (#23) | A small grey moon top left instead of the icon and number; the time in the darker night color |

## Aircraft list (issue #53)

The list rules are covered by native tests (`list_logic.h`, `test_list.cpp`): which aircraft are listed (the same ones as the radar: flying, with a position, inside the range, nearest first), the count next to the title, the altitude text ("1.600 m", rounded to 100 m), the distance text ("17 km", below 10 km "4,5 km"), the row texts and color band, the length and position of the arc-shaped scroll bar, and when the count is unknown (no number, because a 0 means that really nothing flies). The firmware builds with `pio run`; the screen is only checked in the browser preview, with the live or recorded aircraft of the simulator. Tapping a row opens the detail card (#20, see "Detail card"). Scrolling and swipes are tracked in #104 (T03), the look in #102 (T02).

| Check | How | Expected |
|---|---|---|
| Open | On the radar swipe up | The list "In de buurt" slides in from below, scrolled to the top, without page dots |
| Layout | Look at the list with 5 or more aircraft in range | A round X button at the top, the title with the number of aircraft in a small badge next to it, and exactly 5 rows of 60 px between thin divider lines. Rows are not cut off by the round edge. |
| Row content | Compare a row with the radar | Icon in the altitude color, turned to the direction of flight, on a dark round surface. Callsign in white, below it type and altitude in grey, distance on the right. Same aircraft and count as the radar. |
| Scroll | Drag the list up and down, also with a quick flick | The rows follow the finger smoothly. After a flick the list glides on and slows down gradually, like a phone, without a sudden brake (#192: about 1 to 1.5 s for a fast flick). The list stops at the first and last row without bouncing. |
| Scroll bar | Scroll with more than 5 aircraft in range | An arc along the right edge, with an accent part that is as long as the visible share and moves along while scrolling. With 5 aircraft or fewer there is no arc. |
| Close | Tap the X; open again and swipe down at the top of the list | Both go back to the radar. A swipe down while scrolled further down scrolls the list instead. |
| Updates | Keep the list open for a minute | Distances and altitudes update without flicker; rows do not jump while you are not touching the screen, apart from aircraft changing order |
| Empty | Use a moment or range without aircraft | "Geen vliegtuigen in de buurt" in grey and the count 0, but not before the first aircraft data has arrived |
| No data in the list | Pull the internet cable out of the router with the list open and wait about a minute | After about 30 s the icons, callsigns and the count turn grey. After about 60 s the rows go, the list shows "Geen gegevens" in grey and there is no number next to the title. Cable back: the rows and the number return in their colors |
| Speed | 40 or more aircraft at the 80 km range | Opening and scrolling stay smooth. At most 40 rows are listed; the count shows the real number. |

## Detail card (issue #20)

A tap on an aircraft on the radar or on a row in the list opens the detail card (design: `docs/design/schermen/detail.png`). The rules are covered by native tests (`detail_logic.h`, `airlines.h`, `test_detail.cpp`): the airline name from the callsign (a built-in table of common airlines; unknown codes show no name), the texts of the card (altitude in 100 m steps with climbing or descending, speed in km/h and knots, distance with the compass direction seen from home, the direction of flight), leaving out missing type or registration, "x van y" with "dichtstbij" for the nearest, paging round at the ends, and which aircraft a tap picks where touch areas overlap (the one nearest to the finger). The type in words ("Boeing 737-800") comes from the `desc` field of adsb.fi and is tested in `test_aircraft.cpp`; the preview gets mock type names, because its data has none. The firmware builds with `pio run`; the card itself is only checked in the browser preview. The look is tracked in #102 (T02), taps and paging in #104 (T03).

| Check | How | Expected |
|---|---|---|
| Open from the radar | Tap an aircraft icon | The card covers the whole screen, the page dots are gone. Where two icons overlap, the one nearest to your finger opens. |
| Open from the list | Swipe up, tap a row | The card of that aircraft opens; closing it goes back to the list |
| Layout | Compare with the design | X button at the top in the middle, a short arc in the altitude color along the top edge with a gap for the X, plane icon and big callsign, airline in white, type and registration in grey, four tiles of 153 x 92 px, arrow buttons left and right, "1 van 12 · dichtstbij" at the bottom. Nothing is cut off by the round edge. |
| Tiles | Compare with the radar and the list | Hoogte in meters with "Stijgend" or "Dalend" in the altitude color ("Horizontaal" in grey), Snelheid in km/u with knots below, Afstand in km with the direction from home, Richting in degrees with an arrow and the compass name |
| Missing data | Open a small aircraft without callsign or type | Registration or address as the title, no empty dashes, the airline line stays empty |
| Paging | Tap the arrows, swipe left and right on the card | The previous or next aircraft by distance, going round at the ends; "x van y" follows. With one aircraft there are no arrows. |
| Following | Keep the card open for a minute | The values update without flicker and the card stays on the same aircraft, also when the order by distance changes |
| Aircraft gone | Keep the card open on an aircraft that leaves the range or lands | The card closes by itself and the screen below shows again |
| No new data | Open the card and pull the internet cable out of the router (Wi-Fi stays up) | After about 30 s the arc, icon, callsign and "Stijgend" or "Dalend" turn grey; after about 60 s the card closes by itself and "Geen gegevens" shows on the radar |
| Notices | Tap "Opnieuw", "Bereik vergroten" and the "Locatie geschat" card with its text | The buttons do their own work and no detail card opens, also not for an aircraft under the "Locatie geschat" card |
| Close | Tap the X | Back to the radar or the list, swipes work again |
| Smooth | Open the card on the radar with many aircraft | The sweep stops while the card is open and continues when it closes; the card does not flicker (#173) |

## Settings screen (issues #58 and #21)

The rules are covered by native tests (`settings_logic.h`, `model/device_settings.h`, `test_settings.cpp`): brightness steps of 10% between 10% and 100%, the profile arrows wrapping around for any number of profiles, the range per profile (20, 40 or 80 km, anything else falls back to 40), the texts ("1 van 3", "70%", "Van 23:00 tot 7:00"), cutting long profile names at a whole character, which changes need saving, the stored format of brightness and night mode, opening from every main screen and that every row stays inside the round edge. The screen is checked in the browser preview, with three mock profiles; there the brightness dims the preview. What night mode does is in the next section. Swipes and taps are tracked in #104 (T03), the look in #102 (T02), saving in #116 (T06).

| Check | How | Expected |
|---|---|---|
| Open and close | Swipe down on radar, clock and weather. Close with "Gereed", and once with a swipe up | Settings slide in from above and go back to the screen they came from, both ways |
| Layout | Compare with `docs/design/schermen/instellingen.png` | Title, profile with arrows and the name in an accent pill, "1 van 3", the range in one dark pill with the chosen one light, minus, bar and plus with the percentage, night mode with its switch and "Gereed". Nothing is cut off by the round edge. |
| Profile | With two or more profiles, tap the arrows, then "Gereed" | The name and "1 van N" change and wrap around. After "Gereed" clock, weather and radar show the chosen place. With one profile there are no arrows; without profiles it says "Geen profiel". |
| Range | Choose 20, then 80 km for the active profile, then "Gereed" | The ring labels read 10, 15, 20 km and then 40, 60, 80 km; aircraft sit at the right distance. Each profile keeps its own range. |
| Brightness | Tap minus and plus | The backlight changes at once in steps of 10%, not below 10%; the bar and percentage follow |
| Night mode switch | Tap the row | The switch turns accent (on) or grey (off). After "Gereed" between 23:00 and 7:00 the radar follows at once (#23). |
| After "Bereik vergroten" | Tap "Bereik vergroten" on an empty radar, open the settings, choose the range the profile had before, tap "Gereed" | The settings open with the larger range chosen. After "Gereed" the radar uses the range you chose. |
| Saved after a reboot | Change profile, range, brightness and night mode, tap "Gereed", reset the board | Everything is as chosen; the board starts at the saved brightness. Serial shows `Settings: brightness ..`. |
| No needless writes | Open settings and close without changing anything, or change a value and change it back | No `Settings: saved` and no `Profiles` save in the serial log, and the picture does not jump (#173) |
| Writes on change | Change only the brightness and tap "Gereed" | One `Settings: saved` line; the profiles are not written |

## QR code to the profile page (issue #202)

The round button next to "Gereed" on the settings screen opens "Profielen op je telefoon": a QR code with `http://<IP address of the board>`, the name `flightradar.local` for who would rather type, and where to find the PIN. The code holds the IP address because the board cannot know whether a phone finds `flightradar.local`. The PIN (#200) is not in the code, not on this page and not in the serial log: the web page asks for it as before.

Which addresses become a link and the layout are covered by native tests (`profile_link_logic.h`, `test_profile_link.cpp`). The look is checked in the browser preview, where the address is made up. Tracked in #117 (T07).

| Check | How | Expected |
|---|---|---|
| Open and close | Swipe down for the settings, tap the round button next to "Gereed", tap "Terug" | The page with the QR code covers the settings and goes back to them; changes made before are still there. A swipe up on the page leaves the settings. |
| Scan | Scan the code with an iPhone and an Android phone on the same Wi-Fi, also at 10% brightness | The phone offers `http://` with the address of the board, and opens the PIN page |
| PIN | Enter the PIN from the clock (hold a finger on it) | The profiles open. The PIN is not on the QR page, not in the link and not in the serial log. |
| New address | Give the board another address in the router and let it reconnect, open the page again | The code leads to the new address |
| No Wi-Fi | Switch the router off and open the page within 10 seconds | "Nog geen wifi" instead of a code; it appears by itself once Wi-Fi is back |

## Version and build date (issue #63)

The round "i" button left of "Gereed" on the settings screen opens "Over deze radar" with the version and the build date. The version is the Git tag for a release and `dev` for every other build. The date is the day the firmware was compiled (UTC for a release); a local build that reuses old files can show an older date.

The texts and the layout are covered by native tests (`version_logic.h`, `test_version.cpp`). The look is checked in the browser preview, which always shows `v0.2.0` and 24 december 2026. Tracked in #115 (T01).

| Check | How | Expected |
|---|---|---|
| Release | Flash a release, swipe down for the settings, tap the "i" button | The version is the tag of that release, the same as in the serial line `Flight Radar vX.Y.Z starting`, and the date is the day it was built |
| Own build | Flash with `pio run -t upload` after a clean build, open the page | The version is `dev`, the date is today |
| Open and close | Tap "Terug", open it again and swipe up | "Terug" goes back to the settings and keeps changes made there; a swipe up leaves the settings. The text is sharp, the "i" button is easy to hit and does not press "Gereed". |

## Night mode (issue #23)

Between 23:00 and 7:00 local time the radar switches to its night version by itself, when "Nachtmodus" is on in the settings (the default). The time comes from the RTC or NTP; while it is unknown the radar stays in day mode. The look follows the style guide, "Nachtmodus", and `docs/design/schermen/nacht.png`: black background, only the rings and labels of 20 and 40 km (at the 40 km range), a grey N without the arrow, a grey home dot without its ring, only the sweep line at 14 s per revolution, 22 px icons in the night altitude colors, 3 callsigns, a moon instead of the count and dimmed page dots. The notices on the radar have their own night colors; "Locatie geschat" uses the same ones. The clock, weather, list and settings screens keep their day colors, because the style guide has no night version of them, and the backlight stays at the chosen brightness.

The time window, the switch, the unknown time and which rings show are covered by native tests (`nightModeActive()` in `settings_logic.h`, `radarRingVisible()` in `radar_logic.h`, `test_settings.cpp`). In the browser preview "Night (23:48)" shows it. The look is tracked in #102 (T02), switching on time in #111 (T09).

| Check | How | Expected |
|---|---|---|
| Look | Open the radar after 23:00 | As `docs/design/schermen/nacht.png`: calm and dark, two rings, no arrow, moon top left, dimmed dots. Rings and text are still just readable in a dark room at a low brightness. |
| Switches on | Watch the radar when the clock goes from 22:59 to 23:00 | It turns to night within a second, without a flash or a restart of the aircraft |
| Switches off | Watch the radar when the clock goes from 6:59 to 7:00 | It turns back to day: four rings, arrow, fans, count |
| Without Wi-Fi | Between 23:00 and 7:00, reset the board with the router off | The radar starts in night mode, with the time from the RTC |
| Switched off | Between 23:00 and 7:00 switch "Nachtmodus" off and tap "Gereed", then on again | The radar goes to day at once, and back to night |
| Notices | At night, use a quiet moment or block internet on the router | The notice under the home point is black and grey (warnings dark yellow), nothing bright |

## Radar projection (issue #15)

Turning distance and bearing into a point on the screen is pure math and fully covered by native tests (`radarProject()` in `radar_logic.h`): the four directions, a diagonal, the scale at 20, 40 and 80 km, the edge of the range and aircraft without a position. Distance and bearing themselves come from `aircraftDerive()` (haversine). Nothing is drawn with it yet; the aircraft icons in #17 use it. There are no board checks for this story: whether aircraft appear in the right place on the screen is checked with #17.

## Time sync via NTP and RTC (issues #30, #111)

The RTC register encoding, BCD, date conversion and the validity check are covered by native tests (`time_core.h`). `time_sync.cpp` was not compiled and not run: no `pio run` and no board were available. Tracked in #111 (T09).

| Check | How | Expected |
|---|---|---|
| Firmware builds | `cd firmware && pio run` | Build succeeds with `time_sync` (`esp_sntp.h`, `Wire`) |
| NTP at Wi-Fi connect | Boot with Wi-Fi in range, watch serial | `Time: NTP synced, RTC updated` appears shortly after the connection |
| RTC read at boot | After a sync, reset the board with the Wi-Fi router off | `Time: RTC YYYY-MM-DD hh:mm:ss local` shows the correct local time |
| Unset RTC | Remove the RTC battery or first boot without Wi-Fi | `Time: RTC not set, waiting for NTP`, no crash |
| Time zone | Compare the serial time with a phone | Same local time. In summer it is UTC+2, in winter UTC+1. |
| Summer/winter switch | Set the RTC to 2027-03-28 01:59:50 UTC (or 2027-10-31 00:59:50 UTC) via a test sketch and without Wi-Fi | Local time jumps from 01:59 to 03:00 (March) and from 03:00 back to 02:00 (October) |
| Hourly resync | Leave the board on for 2 hours | `Time: NTP synced` appears about every hour |
| RTC address | Check that the PCF85063A answers at I2C address 0x51 | Read and write succeed, no I2C errors |

## Clock screen (issue #31)

The texts (time, Dutch date, button) are covered by native tests (`clock_logic.h`). The firmware builds with `pio run` and the screen was rendered on a PC against LVGL 8.4 and compared with `docs/design/schermen/klok.png`. It has not run on the board. Tracked in #111 (T09).

| Check | How | Expected |
|---|---|---|
| Time and date | Open the clock screen after NTP sync, compare with a phone | Same local time, date in Dutch (for example `maandag 9 november`) |
| Seconds arc | Watch the arc for a minute | It grows clockwise from the top by one step per second and starts empty again at the full minute. No stutter or flicker. |
| Before the time is known | Boot without Wi-Fi and with an unset RTC | `--:--` and `Tijd wordt opgehaald` in grey, the clock fills in after NTP |
| Profile name | Switch to another Wi-Fi network that belongs to a different profile | The name above the time changes. Without profiles the row is hidden. |
| Button to radar | Tap `Naar radar` | The radar opens. Once aircraft data exists (#11) the button reads `X in de buurt`. |
| Sharpness | Look at the big digits and the icons up close | Edges are smooth, no jagged lines on the arc or the ticks |

## Weather fetch (issue #32)

The request, the parsing of the Open-Meteo answer, the retry schedule, Beaufort, wind direction and the weather descriptions are covered by native tests. The parser was also run on a PC against a live Open-Meteo answer for the exact request the firmware sends. The firmware builds with `pio run`. It has not run on the board. Tracked in #129 (T10).

| Check | How | Expected |
|---|---|---|
| Values match | Compare with open-meteo.com or a weather app for the same place | Temperature, wind and weather type roughly match |
| Every 15 minutes | Leave the board on for 35 minutes | A new `Weather:` line about every 15 minutes, not more often |
| No internet | Block internet on the router | `Weather: state server unreachable` and `Weather: fetch failed (server unreachable), retry in 10 s`, then about 20 s, 40 s, 80 s and so on up to 900 s (each up to a quarter shorter, at random; #14, #236). The weather only asks when it is due, so with weather on screen the first failure can take up to 15 minutes. No crash. |
| First attempt fails | Connect through a phone hotspot and reboot, a few times if needed, until the first weather request fails (`Weather: HTTP -1`) | The weather comes in within about 10 s after that failure: by the retry, or sooner with `Weather: aircraft work again, early attempt` when the aircraft work (#236) |
| Back online | Reboot with internet blocked and wait until the weather waits 80 s or more, then unblock internet | At the first good `Aircraft:` line after the failure: `Weather: aircraft work again, early attempt` and a few seconds later the weather, without waiting for the retry (#236). After that the interval is 15 minutes again. The only exception: a second recovery within 2 minutes waits until those 2 minutes are over. |
| No coordinates yet | Finish first-time setup and watch serial | No weather fetch until `Profile 0: ... is at ...` appears, then the first fetch |
| Pause in the UI | Swipe during a weather fetch | The fetch runs in the background task since #190: swiping and the sweep do not pause. See "Fetching in the background (issue #190)". |

## Weather screen (issue #33)

The texts (temperature, wind, rain chance, hour, description) are covered by native tests (`weather_logic.h`). The screen code and the icons follow the same pattern as the clock screen and are added to the browser preview, with mock data in `simulator/main.cpp`. They were not compiled or rendered in this run (no LVGL, SDL or `pio` available), so the first CI build and the preview are the first check. It has not run on the board. Tracked in #129 (T10). The place name next to the profile name in the design ("Thuis · Zaandam") is not shown: profiles only store a postcode, no place name.

| Check | How | Expected |
|---|---|---|
| Layout matches the design | Open the weather screen and compare with `docs/design/schermen/weer.png` | Profile name on top, icon and big temperature, description, wind and rain chance side by side, card with four hours. Nothing is cut off by the round edge. |
| Icons | Look at the big icon and the four small ones in different weather | Sun, half cloudy, cloudy and rain are recognisable and not jagged |
| Values | Compare with a weather app | Temperature, description, wind (for example `ZW 4 Bft`) and rain chance roughly match, hours are the next four whole hours |
| Before the first fetch | Boot without Wi-Fi | `--°`, `Weer wordt opgehaald`, `--` for wind and rain, no forecast card |
| Update | Wait for the next fetch (15 minutes) | Values change without flicker |
| Swipe | Swipe from the clock to the weather and back | The weather screen slides in, the third page dot is active |

## Seconds arc starts over at once (issue #198)

At the full minute the seconds arc used to wipe away from top to bottom, as if it fell. LVGL redrew the whole square around the ring when the arc went back, and the board draws such a large area in strips. The clock screen now redraws only the part of the ring that was lit, in twelve small boxes, so the arc is empty again in one step and then grows on. The split into pieces is covered by native tests (`secondsArcPiece` in `clock_logic.h`). The firmware builds with `pio run`; the browser preview is built by CI. It has not run on the board. Tracked in #111 (T09).

| Check | How | Expected |
|---|---|---|
| New minute | Watch the clock screen across a few full minutes | At second 0 the arc is empty at once and grows on from the top. No wipe from top to bottom, no flicker of the digits or the ticks. |

## Steady clock and weather screens (issue #159)

The clock and weather screens are refreshed on every pass of the main loop (about 200 times per second). They used to set the text color and the hidden flag each time, which made LVGL redraw them constantly. They now only touch a text, color, icon or the hidden flag when the value changes (`ui/lv_util.h`). The firmware builds with `pio run`; the browser preview is built by CI. It has not run on the board. Tracked in #102 (T02).

| Check | How | Expected |
|---|---|---|
| Clock is calm | Watch the clock screen for a minute with Wi-Fi connected | Digits, date and button stand still. Only the seconds arc moves, one step per second. No jitter, flicker or stutter. |
| Weather is calm | Watch the weather screen for a minute | Nothing moves or flickers between fetches |
| Swipe stays smooth | Swipe between radar, clock and weather a few times | The slide is as smooth as before or smoother |
| Before the time and weather are known | Boot without Wi-Fi | `--:--` and the waiting texts in grey, no forecast card, the screens stand still |

## Aircraft fetch (issue #11)

The request path, the radius in nautical miles and the fetch schedule are covered by native tests (`aircraft_fetch_core.h`). The request was first sent from a PC to adsb.lol (`/v2/point/52.4386/4.8133/22`): HTTP 200, 13 aircraft, about 6 kB; at 80 km about 11 kB. Since issue #182 the board uses adsb.fi (`https://opendata.adsb.fi/api/v2/lat/52.4386/lon/4.8133/dist/22`), checked from a PC on 23 December 2026: HTTP 200, same fields, list called `aircraft`. adsb.lol allows only 500 requests a day without a key. Still to check in T11 (#137): the board keeps showing aircraft for a whole day. The firmware builds with `pio run`. The fetch task, TLS on the board and the hand-over to the radar have not run on the board. Tracked in #137 (T11).

The fetch runs in its own FreeRTOS task on core 0, so the UI loop on core 1 does not wait for the HTTPS request. The answer is collected in PSRAM, not in the internal heap. When the active profile moves to another place, the radar and the count on the clock are emptied at once and a list that was still being fetched for the old place is dropped (the place check is covered by native tests, `PlaceWatch` in `aircraft_fetch_core.h`; issue #141).

| Check | How | Expected |
|---|---|---|
| Radar shows them | Look at the radar after the first fetch | The aircraft appear and move a little every 10 s. Compare a few with adsb.lol or Flightradar24 for the same place. |
| UI stays smooth | Swipe and watch the radar during a fetch | No pause of a second when a fetch runs |
| No internet | Block internet on the router | See "Error handling for online data (issue #14)" below |
| Heap over time | Leave it on for an hour and compare `free heap` in the log | Free heap stays about the same |
| Other place | Switch to a profile at another place (connect to its network, or change the postcode of the active profile) | The radar empties and the clock shows "Naar radar" right away; within a few seconds the aircraft of the new place appear. No aircraft of the old place show up in between. |

## Error handling for online data (issue #14)

The states, the backoff (cap and jitter), `Retry-After`, the optional quota headers (`x-ratelimit-*`, as sent by adsb.lol) and the rules for old data are covered by native tests (`test_fetch_health.cpp`, `test_aircraft.cpp`, `test_weather.cpp`). The firmware builds with `pio run`. Nothing of this has run on the board. The rules are in `docs/decisions.md`, section 5. The aircraft checks are tracked in #137 (T11), the weather checks in #129 (T10) and the Wi-Fi check in #92 (T04).

What the radar shows while the data is missing ("Geen gegevens", grey and disappearing aircraft) is in the next section.

| Check | How | Expected |
|---|---|---|
| Quota in the log | Only when the aircraft server sends `x-ratelimit-*` headers (adsb.lol does, adsb.fi does not): watch serial | After each aircraft line: `Aircraft: quota 290 of 500 left, full again in 10927 s` (numbers of the moment); the count goes down by one per request. With adsb.fi there is no quota line. |
| Quota used up | Only with a server that sends a quota: let it run until the quota is 0 | The last list is shown, then `Aircraft: state rate limited` and `Aircraft: rate limited, next request in ... s` with the time until the reset. No requests until then (no new `Aircraft:` lines). After 30 s the aircraft turn grey, after 60 s: `Aircraft: no new list for 60 s (rate limited), radar cleared`, radar and list empty, "Geen gegevens" with "Te druk", no "Geen vliegtuigen in bereik". |
| HTTP 429 | If the server answers 429 (log `Aircraft: HTTP 429`) | `Aircraft: fetch failed (rate limited)` and a wait of 120 s without `Retry-After` (style guide version 6), otherwise as long as `Retry-After` or the quota reset says, at least 60 s. A new range or profile does not start a request during the wait. |
| Back online | Unblock internet | At the next retry the aircraft come back, `Aircraft: state ok`, then every 10 s again |
| Wi-Fi down | Switch the router off | `Aircraft: state no network` and `Weather: state no network` once, no requests, no crash. Aircraft turn grey after 30 s and go after 60 s; "Geen wifi" covers the radar. When the router is back, fetching starts again by itself (see also T04). |
| Empty sky while failing | With an empty radar ("Geen vliegtuigen in bereik" visible), block internet | The message disappears at the first failed fetch, because an empty radar no longer means nothing flies |
| Weather kept | Wait until the weather is on screen, then block internet for at least 20 minutes and less than 2 hours (do not reboot) | The weather screen keeps the last weather, also after `Weather: fetch failed` |
| Weather too old | Block internet for more than 2 hours (or note it during a long outage) | `Weather: no new weather for 120 min, cleared`; the weather screen shows `--°` and `Weer wordt opgehaald` |
| Postcode lookup | Finish first-time setup with internet blocked | `Profile 0: postcode lookup failed, retry in 30 s`, then about 60, 120 s and so on up to 600 s; after unblocking the next try finds the coordinates |

## "Geen gegevens" on the radar (issue #14)

When fetching the aircraft fails and no aircraft are left on the radar, the radar shows "Geen gegevens" (7g, style guide v6, "Meldingen op de radar", `docs/design/schermen/status-geen-gegevens.png` and `status-geen-gegevens-nacht.png`): a yellow warning triangle and title, a second line with the reason and a countdown, and an "Opnieuw" button. The reasons: "Geen internet" (the name of adsb.fi cannot be looked up, or adsb.fi does not answer and the weather service cannot be reached either: the board then tries a plain connection to it, only right after a failed connection, so an attempt never takes more than 20 s), "Geen antwoord" (adsb.fi does not answer while the internet works, answers with an error code or with something that cannot be read, or gives no answer within 8 s) and "Te druk" (HTTP 429, no button). The countdown follows the retries: 10 s, 30 s, 60 s, then every 2 min, per second under 1 min ("30 s") and in whole minutes rounded up from 1 min ("2 min"). During an attempt the line says "Bezig met nieuwe poging" and "Opnieuw" is disabled. "Opnieuw" starts an attempt at once (at least 2 s after the previous request). The notice goes as soon as a fetch works again. If an attempt cannot be cut short (a slow DNS lookup), the notice still shows after 8 s.

Aircraft without new data stay as they are for 30 s, then the aircraft, their callsigns and the count top left turn grey (Gedempt, at night `#4A5462`), and after 60 s they go; then "Geen gegevens" shows. Should the firmware ever fetch less often than once per 15 s, these limits become 2 and 4 times that interval.

The rules (reason, line, countdown, button, failing after 8 s, grey and gone) are in `ui/radar_no_data_logic.h` and covered by native tests (`test_no_data.cpp`); the retry steps, "Opnieuw" and the 2 min after a 429 in `test_aircraft.cpp`. The firmware builds with `pio run`. The look and the countdown were checked in the browser preview (buttons "No internet", "No answer", "Too busy", "Data stops" and the night button). Nothing of this has run on the board. Tracked in #137 (T11).

| Check | How | Expected |
|---|---|---|
| No answer | Only if you can: block only `opendata.adsb.fi` (for example in the router or a Pi-hole) and keep the rest of the internet | Serial `Aircraft: weather service reachable`, the radar shows "Geen antwoord, opnieuw over ..." (if the block makes the name lookup fail, "Geen internet" is expected instead) |
| 8 s limit | Watch an attempt while the internet is out | "Geen gegevens" shows at the latest 8 s after an attempt started, also when the log shows the attempt itself took longer (slow DNS) |
| Back online | Put the cable back | At the next attempt (or after "Opnieuw") the notice goes and the aircraft come back in their colors |
| Too busy | Only if adsb.fi answers 429 (log `Aircraft: HTTP 429`) | "Te druk, opnieuw over 2 min" without a button (or the time from `Retry-After`) |
| Night | Between 23:00 and 7:00, with night mode on (#23) | Title and triangle in dark yellow, black panel, grey line and button border; grey aircraft in `#4A5462` |

## Free memory (issue #231)

The aircraft lists that are used only when new aircraft arrive or on a tap sit in PSRAM: the newest list, the two lists of the fetch task and the copies of the radar and the detail card (`model/list_memory.h`). In the build the fixed internal memory goes from 136.6 kB to about 100 kB (v0.2.0: 120 kB).

On top of that the list "In de buurt" creates a row on the screen for every aircraft in range, at most 40, also when the list is closed, and keeps those rows. So free heap drops when more aircraft come in range than before since the start, and stays there. A 32-bit build of the screens on a PC with a counter on the memory of LVGL showed about 985 bytes per row: from 20 to 40 aircraft costs 19.7 kB, and opening the list costs nothing. That fits the drop of about 19 kB that the board test of v0.2.0-beta2 measured at 80 km; it was not measured on the board itself. The rows now share their styles and take about 710 bytes, with exactly the same picture in that PC build. Nothing of this has run on the board. The checks belong to T11 (#137).

| Check | How | Expected |
|---|---|---|
| Free heap at 80 km | Restart the board at 40 km, note `free heap` and the number of aircraft in the `Aircraft:` lines. Set the range to 80 km at a busy hour, wait a few minutes and go back to 40 km | Free heap drops by about 0.7 kB for each extra aircraft, counted up to 40, and does not come back at 40 km. It stays well above 50 kB, `largest block` stays about the same after the 40th aircraft. No `could not receive the answer` lines |
| Opening the list | At 80 km with 40 or more aircraft: note `free heap`, open and close the list a few times and wait for the next `Aircraft:` line | Free heap stays about the same |
| Switching profiles | At 80 km switch profile ten times quickly | Free heap stays well above 50 kB in every `Aircraft:` line, no `Memory allocation failed` |
| Picture stays in place | Watch the radar with the sweep at 80 km for ten minutes, also at the moment new aircraft arrive (every 10 s) and while switching profiles | The picture never shifts sideways and the sweep does not stutter |
| No memory messages | Read the serial log from the start | No `Aircraft: no memory` lines |

## Fetching in the background (issue #190)

The postcode lookup, the location via IP and the weather are fetched in a background task on core 0 (`BackgroundFetcher`), like the aircraft already were, so the screen never waits for the network. Every HTTPS request (`HttpsGet`, also for the aircraft) stops within 8 s (style guide version 6), also when the server accepts the connection and then says nothing; only one request runs at a time. The aircraft retry after 10, 30 and 60 s and then every 2 minutes. The setup portal no longer pauses the screen for half a second after "Opslaan", and every pass of the UI loop that takes 200 ms or more is logged as `Loop: blocked for N ms`, so a stutter can be traced. The time split, the reading of the answer, the job order and the retry steps are covered by native tests (`test_background.cpp`, `test_aircraft.cpp`). The firmware builds with `pio run`. Nothing of this has run on the board. The checks below belong to T11 (#137); the weather row also to T10 (#129).

| Check | How | Expected |
|---|---|---|
| Spinner during connect | Do first-time setup via the phone and watch "Verbinden met wifi" | The arc keeps turning smoothly while the board connects and looks up the postcode. Note any `Loop: blocked for N ms` lines in the log and what comes right before them (for example `Profile web: ... mDNS start N ms`) |
| Postcode in the background | Same setup, watch serial | `Profile 0: looking up <postcode>`, then `Background: postcode lookup took N ms` and `Profile 0: <postcode> is at ...`. No `Loop: blocked` line around it |
| IP location in the background | Use a profile without a postcode, reboot | `Background: IP location took N ms`, then `IP location: about ...`. The sweep keeps turning meanwhile |
| Weather in the background | Swipe to the weather screen and back during a fetch (every 15 min, or right after boot) | `Background: weather took N ms`; swiping does not pause |
| Silent server | Only if you can: a hotspot that lets the connection through but drops the answers | Each attempt ends with `HTTP -100` (time limit) after about 8 s, the screen keeps running |
| Back online | Put the cable back | Aircraft, weather and postcode come back by themselves; the aircraft retry starts at 10 s again after a success |
| Free heap | Watch `free heap` in the `Aircraft:` lines for an hour | About the same as before, no downward trend |

## Live aircraft in the browser preview (issue #127)

Moving aircraft between updates (`aircraft_motion.h`) is covered by native tests: distance and direction after 30 and 60 s in several directions, aircraft that stand still or have no position, and sorting nearest first. The simulator code compiles without errors for the browser and the PC (syntax check with stand-in SDL headers); the page script parses. The real check is the browser preview of the PR. No board checks: this only concerns the preview.

| Check | How | Expected |
|---|---|---|
| Live data | Open the preview | Under the screen: "Live data from adsb.lol, fetched N minutes ago". The radar shows the aircraft around Zaandam. |
| No ground traffic | Look around Schiphol (south of Zaandam) | No pile of orange icons on the airport: aircraft on the ground are left out, and the 4 callsigns go to flying aircraft |
| Moving | Watch the radar for a minute | The aircraft move a little every second in their direction of flight; the callsigns stay with the same aircraft and do not jump from side to side |
| Place | Click "Heemskerk", then "Zaandam" | The radar switches to the aircraft around that place |
| Reload | Leave the page open for 10 to 15 minutes | When the live-data branch has a new file, the aircraft jump to their new positions and the age goes back to a few minutes |
| Fallback | Block `raw.githubusercontent.com` in the browser developer tools (Network, block request URL) and reload | Under the screen: "Live data not available: showing a recording of real data from adsb.lol." The radar plays the recording. |

## Fake aircraft source (issue #13)

A recording of real adsb.lol data around the center of Zaandam (7 frames, 10 s apart, 16 to 20 aircraft, recorded at night) is played back by `FakeAircraftSource` through the same parser as live data. The simulator and the browser preview use it. Native tests check that every frame parses, the 10 s step, that aircraft move between frames and that it starts again after the last frame. Both board builds (`waveshare_s3_lcd_21` and `waveshare_s3_lcd_21_fake`) build with `pio run`. The fake build has not run on the board. Tracked in #137 (T11).

| Check | How | Expected |
|---|---|---|
| Preview | Open the browser preview of the PR | 10 to 20 aircraft on the radar that jump a little every 10 s; after about a minute they jump back once |
| Fake build on the board | `pio run -d firmware -e waveshare_s3_lcd_21_fake -t upload`, no Wi-Fi needed | The radar shows the recorded aircraft and they move every 10 s, also without network. The clock shows the count. No `Fake aircraft: frame N of the recording could not be read` lines in the serial log (that line appears only when a frame of the recording is broken). |

## Aircraft JSON parser (issue #12)

The parser for the adsb.lol and adsb.fi answers is covered by native tests, which run in CI: a real adsb.lol aircraft, an aircraft on the ground, one without a position, missing fields, the adsb.fi list name, an empty list, broken JSON, an answer with more aircraft than fit in the list and the type in words from `desc` (without the part in brackets, cut at a space, "Boeing 737-800" instead of capitals). On the board it runs inside the aircraft fetch (#11). Tracked in #137 (T11, see "Aircraft fetch").

| Check | How | Expected |
|---|---|---|
| Real answer on the board | Fetch around a profile and compare the serial log with the answer of the same URL in a browser | Count matches the `total` in the answer (up to 64), nearest aircraft first, callsigns without spaces |
| Memory | Log free heap before and after 100 parses | Free heap stays the same: no leak |
| Busy sky | Use a range of 80 km around Schiphol at a busy hour | Parsing takes well under a second and the list holds the 64 nearest aircraft |

## Startup animation test program (issue #148)

A separate program (`firmware/bench/startup_animation/`, environment `bench_startup`) measures if the board can play the startup animation. It builds with `pio run` and the pictures were checked on a PC against LVGL 8.4 and compared with the GIFs in `docs/design/opstartanimatie/`. It has not run on the board. The steps and how to read the report are in [startup-animation.md](startup-animation.md). Tracked in #161 (T13).

| Check | How | Expected |
|---|---|---|
| Speed of tests 1 and 4 | Run the program, first table in the report | `longest` under 83.3 ms, preferably under 60 ms |
| Other ways of drawing | Compare tests 2, 3 and 5 with test 1 | The differences are known, so we can choose |
| Wi-Fi at the same time | Test 6, with the network filled in in `secrets.h` | No visible stops while scanning and connecting |
| Saving at the same time | Test 7 | The time of saving is known. The picture does not jump or flash |
| Tearing | Film tests 1 to 4 in slow motion | No horizontal cuts in the airplane or the trail |
| Power-on | Unplug for a minute, plug in, look at the display and then at the report | No flash of light before the first picture. The report has the start times and says if the clock chip kept running |

## Browser preview (issue #19)

The simulator builds and runs natively on Linux (SDL2, screenshot checked). The browser build runs in GitHub Actions.

| Check | How | Expected |
|---|---|---|
| Preview opens | Open the preview link in the PR comment | The radar placeholder and page dots appear in a round frame |
| Swiping works | Drag left, right, up and down with the mouse, and on a phone with a finger | Screens change like on the device, dots follow |
| Matches the board | Compare the preview with the board once it arrives | Same colors, fonts and layout |

## Display and touch

### Picture shifting sideways (issue #173)

The panel reads its frame buffer from PSRAM about 44 times a second. The LVGL draw buffers now sit in internal RAM (2 x 20 lines) and the pixel clock is 12 MHz instead of 16 MHz, so the panel gets its pixels in time. Before this the picture jumped to the right and came back in on the left, on the clock and weather screens and on the radar before the first aircraft arrived. Verified on the board by Mick on 23 December 2026: radar after startup, clock and weather no longer shift. Free internal heap after the first aircraft fetch went from about 195 kB to about 150 kB. The panel setup passed a bounce buffer size, but Arduino core 2.0.17 (ESP-IDF 4.4) has no bounce buffer and Arduino_GFX ignores the value there; since #141 it is 0, so the code matches what really runs. Nothing changes on the board, the checks below cover it. Still to check in T02 (#102):

| Check | How | Expected |
|---|---|---|
| No shift over a longer time | Leave the board on the clock and weather screens for an hour, swipe now and then | The picture never jumps sideways |
| No shift with many aircraft | Range 80 km, many aircraft and the sweep running | The picture stays in place, no stripes |
| Memory stays enough | Watch `free heap` in the serial log for an hour | It stays well above 50 kB and the board does not restart |

### Sweep tearing (issue #205)

On the board the sweep line sometimes broke into pieces: parts of the line lagged behind the rest. The panel reads its single frame buffer in PSRAM top to bottom, about 44 times a second, while LVGL writes a changed area into it in bands of 20 rows. When the panel passed the sweep area halfway through those writes, that frame showed part of the old and part of the new line (tearing). The firmware now starts the RGB panel itself, so it hears the vsync interrupt of every frame, and writes each band just after the panel has read past it: that frame still shows the old picture there and the next frame shows the whole new one. The timing math is covered by native tests (`scanout_logic.h`, `test_display.cpp`), including a simulated sweep redraw for every vsync phase. The firmware builds with `pio run`; nothing of this runs in the browser preview. Pixel clock (12 MHz) and draw buffers (2 x 20 lines in internal RAM) from issue #173 are unchanged. Still to check in T02 (#102):

| Check | How | Expected |
|---|---|---|
| Sweep in one piece | Watch the radar for a few minutes, in the day mode, with and without aircraft (80 km range at a busy time) | The sweep line and its fans stay one straight, connected shape; no part lags behind |
| Rest of the screen | Swipe between radar, clock, weather and list, open the settings and a detail card | Everything draws as before: no stripes, no wrong colors, touch reacts as fast as before |
| No shift (issue #173) | Leave the board on the radar for an hour | The picture never jumps sideways |
| No shift while connecting (issue #226) | Press RESET five times and watch `Verbinden met wifi` until the radar appears. Also finish the setup on the phone once. Tracked in #92 (T04). | The picture stays still. If it still jumps, note the last serial line before the jump. |

If the sweep still tears now and then: a redraw only stays in one piece when LVGL renders it within about one frame (23 ms). Note how often it happens and how many aircraft are in range.

### Panel setup over hardware SPI (issue #149)

The ST7701S panel gets its register setup over the ESP32 SPI hardware (GPIO 2 clock, GPIO 1 data), with reset and chip select on the I/O expander. Verified on the board with a test build: a test image of red, green, blue and white stripes showed the right colors, stable over several resets, and the setup screen shows the Wi-Fi QR code. Still to check with the next release, in T01 (#115):

| Check | How | Expected |
|---|---|---|
| Picture after flashing the release | Flash `-full.bin` of the next beta and press RESET a few times | The QR code appears every time, no black screen and no wrong colors |
