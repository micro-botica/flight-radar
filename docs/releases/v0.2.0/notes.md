## Wat is er nieuw

De radar vertelt nu zelf wat er aan de hand is: of hij nog zoekt, of er echt niets vliegt, of dat het ophalen niet lukt. Ook zie je het aantal vliegtuigen en de tijd op de radar, en is de profielpagina beveiligd met een pincode.

- **Aantal en tijd op de radar:** linksboven staat hoeveel vliegtuigen er zijn, rechtsboven hoe laat het is.
- **Vliegtuigen zoeken:** deze melding staat er zolang de eerste vliegtuigen nog niet binnen zijn.
- **Geen gegevens:** lukt het ophalen niet, dan zie je waarom en wanneer het bord het opnieuw probeert. Met "Opnieuw" probeer je het meteen. Bij "Te druk" is die knop er niet en wacht het bord zelf.
- **Oude vliegtuigen verdwijnen:** zonder nieuwe gegevens worden vliegtuigen na 30 seconden grijs en na 60 seconden zijn ze weg.
- **Locatie geschat:** is er geen postcode of wordt hij niet gevonden, dan schat het bord je plek via je internetverbinding. Dat gaat via de dienst FreeIPAPI, die daarbij je internetadres ziet. Een geel label laat zien dat het een schatting is.
- **Pincode voor de profielpagina:** `http://flightradar.local` vraagt nu om een pincode van 6 cijfers. Je vindt hem door op het klokscherm een leeg stuk even ingedrukt te houden.
- **Rustiger bij veel vliegtuigen:** namen op de radar overlappen elkaar en de vliegtuigen niet, en springen minder heen en weer.
- **Vloeiender beeld:** het ophalen van postcode en weer gebeurt nu op de achtergrond. Ook is het scheuren van de draaiende lijn aangepakt en begint de secondenboog op de klok elke minuut meteen opnieuw.

## Zo ziet het eruit

| Radar | Lijst | Klok | Weer |
|---|---|---|---|
| ![Radar](https://raw.githubusercontent.com/micro-botica/flight-radar/v0.2.0/docs/releases/v0.2.0/radar.png) | ![Lijst](https://raw.githubusercontent.com/micro-botica/flight-radar/v0.2.0/docs/releases/v0.2.0/list.png) | ![Klok](https://raw.githubusercontent.com/micro-botica/flight-radar/v0.2.0/docs/releases/v0.2.0/clock.png) | ![Weer](https://raw.githubusercontent.com/micro-botica/flight-radar/v0.2.0/docs/releases/v0.2.0/weather.png) |

| Geen vliegtuigen | Verbinden met wifi | Geen wifi | Instellen |
|---|---|---|---|
| ![Geen vliegtuigen](https://raw.githubusercontent.com/micro-botica/flight-radar/v0.2.0/docs/releases/v0.2.0/no-aircraft.png) | ![Verbinden met wifi](https://raw.githubusercontent.com/micro-botica/flight-radar/v0.2.0/docs/releases/v0.2.0/wifi-connecting.png) | ![Geen wifi](https://raw.githubusercontent.com/micro-botica/flight-radar/v0.2.0/docs/releases/v0.2.0/wifi-none.png) | ![Instellen](https://raw.githubusercontent.com/micro-botica/flight-radar/v0.2.0/docs/releases/v0.2.0/setup.png) |

De radar draait rond, en vegen gaat van radar naar klok en weer:

![Radarzwaai](https://raw.githubusercontent.com/micro-botica/flight-radar/v0.2.0/docs/releases/v0.2.0/radar-sweep.gif) ![Vegen tussen schermen](https://raw.githubusercontent.com/micro-botica/flight-radar/v0.2.0/docs/releases/v0.2.0/swipe.gif)

De beelden komen uit de simulator, met opgenomen vliegtuigen boven Zaandam. De wifinaam en het wachtwoord op de beelden zijn verzonnen.

## Installeren

Je hebt geen PlatformIO nodig. Open [esptool-js](https://espressif.github.io/esptool-js/) in Chrome of Edge, sluit het bord aan met USB-C, klik op **Connect** en kies het bord. Zie je het bord niet, houd dan BOOT ingedrukt, druk op RESET en laat BOOT los.

- **Nieuw bord, of helemaal opnieuw beginnen:** schrijf `flight-radar-v0.2.0-full.bin` naar adres `0x0`. Dit wist opgeslagen wifi en locaties. Na RESET toont het bord een QR-code om wifi en je locatie in te stellen.
- **Bijwerken, instellingen blijven bewaard:** schrijf `flight-radar-v0.2.0-update.bin` naar adres `0x10000` op een bord waar Flight Radar al op draait.

Met `SHA256SUMS.txt` kun je controleren of een bestand goed is gedownload. Meer uitleg staat in de [README](https://github.com/micro-botica/flight-radar#releases).

## Bekende problemen

- Voor v0.2.0 is nog geen test op het bord vastgelegd. De nieuwe onderdelen zijn alleen op de computer gecontroleerd. Dat geldt ook voor de oplossingen voor de scheurende lijn ([#205](https://github.com/micro-botica/flight-radar/issues/205)) en het haperende beeld tijdens het ophalen ([#190](https://github.com/micro-botica/flight-radar/issues/190)).
- Bij het testen van v0.1.0 duurde het eerste verbinden met wifi soms ongeveer 25 seconden ([#92](https://github.com/micro-botica/flight-radar/issues/92)).
- Instellen met de telefoon is alleen met Android getest, nog niet met iPhone of Windows ([#99](https://github.com/micro-botica/flight-radar/issues/99)).
- Het scherm met de QR-code is nog in het Engels ([#218](https://github.com/micro-botica/flight-radar/issues/218)).
- De lijst stopt onnatuurlijk na een snelle veeg ([#192](https://github.com/micro-botica/flight-radar/issues/192)).

<!-- GitHub adds the list of merged pull requests below this line (--generate-notes). -->
