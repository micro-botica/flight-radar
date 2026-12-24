<!--
Release notes template. Copy it to docs/releases/vX.Y.Z/notes.md, replace
vX.Y.Z everywhere (also in the image links) and fill in the sections. The
images come from `python tools/release_media.py vX.Y.Z` and must be merged
into main before the tag is made, otherwise the links do not work yet.
See "Making a release" in README.md. Remove this comment.
-->

## Wat is er nieuw

Twee tot vier zinnen in gewone taal: wat zie je of kun je nu dat eerst niet kon.

- Eerste nieuwe ding.
- Tweede nieuwe ding.

## Zo ziet het eruit

| Radar | Lijst | Klok | Weer |
|---|---|---|---|
| ![Radar](https://raw.githubusercontent.com/micro-botica/flight-radar/vX.Y.Z/docs/releases/vX.Y.Z/radar.png) | ![Lijst](https://raw.githubusercontent.com/micro-botica/flight-radar/vX.Y.Z/docs/releases/vX.Y.Z/list.png) | ![Klok](https://raw.githubusercontent.com/micro-botica/flight-radar/vX.Y.Z/docs/releases/vX.Y.Z/clock.png) | ![Weer](https://raw.githubusercontent.com/micro-botica/flight-radar/vX.Y.Z/docs/releases/vX.Y.Z/weather.png) |

| Geen vliegtuigen | Verbinden met wifi | Geen wifi | Instellen |
|---|---|---|---|
| ![Geen vliegtuigen](https://raw.githubusercontent.com/micro-botica/flight-radar/vX.Y.Z/docs/releases/vX.Y.Z/no-aircraft.png) | ![Verbinden met wifi](https://raw.githubusercontent.com/micro-botica/flight-radar/vX.Y.Z/docs/releases/vX.Y.Z/wifi-connecting.png) | ![Geen wifi](https://raw.githubusercontent.com/micro-botica/flight-radar/vX.Y.Z/docs/releases/vX.Y.Z/wifi-none.png) | ![Instellen](https://raw.githubusercontent.com/micro-botica/flight-radar/vX.Y.Z/docs/releases/vX.Y.Z/setup.png) |

De radar draait rond, en vegen gaat van radar naar klok en weer:

![Radarzwaai](https://raw.githubusercontent.com/micro-botica/flight-radar/vX.Y.Z/docs/releases/vX.Y.Z/radar-sweep.gif) ![Vegen tussen schermen](https://raw.githubusercontent.com/micro-botica/flight-radar/vX.Y.Z/docs/releases/vX.Y.Z/swipe.gif)

De beelden komen uit de simulator, met opgenomen vliegtuigen boven Zaandam. Op het bord ziet het er hetzelfde uit.

## Installeren

Je hebt geen PlatformIO nodig. Open [esptool-js](https://espressif.github.io/esptool-js/) in Chrome of Edge, sluit het bord aan met USB-C, klik op **Connect** en kies het bord. Zie je het bord niet, houd dan BOOT ingedrukt, druk op RESET en laat BOOT los.

- **Nieuw bord, of helemaal opnieuw beginnen:** schrijf `flight-radar-vX.Y.Z-full.bin` naar adres `0x0`. Dit wist opgeslagen wifi en locaties. Na RESET toont het bord een QR-code om wifi en je locatie in te stellen.
- **Bijwerken, instellingen blijven bewaard:** schrijf `flight-radar-vX.Y.Z-update.bin` naar adres `0x10000` op een bord waar Flight Radar al op draait. Is het bord al eens via wifi bijgewerkt, dan is dit niet genoeg: zie [Going back to an older version](https://github.com/micro-botica/flight-radar#going-back-to-an-older-version).
- **Bijwerken via wifi (vanaf v0.4.0):** open `http://flightradar.local/update`, vul de pincode in en kies `flight-radar-vX.Y.Z-update.bin`. Laat het bord daarna nog een minuut aan staan.

Met `SHA256SUMS.txt` kun je controleren of een bestand goed is gedownload. Meer uitleg staat in de [README](https://github.com/micro-botica/flight-radar#releases).

## Bekende problemen

- Wat nog niet werkt of nog niet op het bord is getest, met een link naar het issue.

<!-- GitHub adds the list of merged pull requests below this line (--generate-notes). -->
