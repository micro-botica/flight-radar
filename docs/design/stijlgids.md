# Stijlgids Modern (Flight Radar display)

Versie 6, 24 december 2026. Bron: canvas "Flight Radar display", pagina "Uitwerking Modern". Scherm: rond IPS, 480 x 480 px, middelpunt (240, 240), 0,11 mm per pixel.

## Wat is er veranderd sinds versie 5

- Nieuwe pogingen: 10 s, 30 s, 60 s en dan steeds 2 min (was 30 s, 60 s, 2 min). Begint opnieuw bij 10 s zodra het ophalen gelukt is.
- "Geen antwoord" geldt ook bij een foutcode of een onleesbaar antwoord. De foutcode voor te veel aanvragen (429) hoort bij "Te druk".
- De grenzen van 30 s (grijs) en 60 s (weg) blijven. Ze passen bij elke 10 s ophalen. Wordt dat ooit minder dan eens per 15 s, maak ze dan 2 en 4 keer die tussentijd.
- De zin over de titel van 7d in 19 px vervalt. De titel is bij alle meldingen 20 px.
- Limiet zonder antwoord: 8 s in plaats van 20 s, voor de hele poging samen (verbinden, beveiligde verbinding en antwoord). Kan een poging niet op tijd worden afgebroken, dan toont het scherm na 8 s toch 7g.
- 7f: "Dit duurt langer dan normaal" verschijnt na 4 s in plaats van 8 s.
- 7f: verschijnt meteen, zonder eerst 0,8 s te wachten (bordtest van 24 december 2026: ophalen duurt altijd langer dan 1 s, dus de radar was onnodig leeg).

## Wat is er veranderd in versie 5 (ten opzichte van versie 4)

- Nieuwe sectie "Meldingen op de radar" met teksten, maten, kleuren en regels voor 7d, 7f en 7g samen.
- Nieuwe melding 7f "Vliegtuigen zoeken" en nieuwe melding 7g "Geen gegevens", allebei met een nachtversie.
- Nieuwe regel voor vliegtuigen zonder nieuwe gegevens: na 30 s grijs, na 60 s weg.
- Het aantal linksboven toont geen getal zolang het onbekend is.
- Voor 7d zijn nu ook de posities en nachtkleuren vastgelegd. Het ontwerp van 7d is niet veranderd.

## Wat is er veranderd in versie 4 (ten opzichte van versie 3)

- Nieuwe sectie "Opstartanimatie": twee animaties (Thuiskomen en Gevonden) met tijdlijn, nachtversie en overgangen naar Verbinden en QR-code.
- Nieuwe instelling op de telefoon: Thuiskomen, Gevonden, Willekeurig of Uit, plus een naam die in beeld komt.
- Nieuw vliegtuig in bovenaanzicht, alleen voor de opstartanimatie. Het radaricoon blijft hetzelfde.
- Aan de bestaande schermen, kleuren en maten is niets veranderd.

## Wat is er veranderd in versie 3 (ten opzichte van versie 2)

- Ringlabels staan gecentreerd op de noordas, net binnen hun ring, in plaats van rechts uitgelijnd links van de as. Het rijtje stond scheef omdat "40 km" breder is dan "20" en "30".
- Elk ringlabel heeft een eigen vakje in de achtergrondkleur. Daardoor blijft het leesbaar als de sweep of een ringlijn erachter langs gaat.
- Vaste tekenvolgorde: ringen, sweep, ringlabels, vliegtuigen, callsigns, randinfo.
- Callsigns mogen niet over een ringlabel vallen. De regel tegen overlap behandelt ringlabels als obstakel.
- Zie "Ringlabels" onder "Radarscherm" voor de exacte posities.

## Wat is er veranderd in versie 2 (ten opzichte van versie 1)

- Radar verkleind: buitenste ring op straal 180 px in plaats van 200 px. Dat is 4,5 px per km bij een bereik van 40 km.
- Kleinste tekst is 15 px in plaats van 13 px. Callsigns op de radar zijn 18 px, tijd en aantal 20 px.
- Kleine tekst is altijd Inter 600. Inter 500 wordt alleen nog voor de datum op de klok gebruikt.
- Lijnen zijn hele pixels: binnenringen 1 px, buitenring 2 px, sweeplijn 2 px. Alle ringen gebruiken de kleur Lijn sterk.
- Ringlabels staan links van de noordas in plaats van op de westas. De ring van 10 km heeft geen label meer.
- Op de radar krijgen maximaal 4 vliegtuigen een callsign (was 6).
- Geen gestippelde cirkel meer bij "Locatie geschat": het is een doorgetrokken ring van 2 px.
- Instellingen: het locatieprofiel kies je met pijltjes, zodat het voor elk aantal profielen werkt.

## Kleuren

| Naam | Hex | Gebruik |
|---|---|---|
| Achtergrond | `#0A0E13` | Achtergrond van alle schermen |
| Vlak | `#121922` | Kaarten, panelen, ronde knoppen |
| Vlak 2 | `#1A2330` | Badges, scheidingslijnen in lijsten, spoor van voortgangsboog |
| Lijn | `#1F2A36` | Spoor van schuifbalk en helderheidsbalk |
| Lijn sterk | `#2E3B4A` | Alle afstandsringen, randen van knoppen |
| Tekst | `#E8EEF5` | Standaard tekst |
| Tekst wit | `#FFFFFF` | Grote cijfers, titels, actief paginabolletje |
| Tekst 2 | `#C9D3DE` | Ondertitels, datum, tijd en aantal op de radar |
| Gedempt | `#7C8B9C` | Labels, ringlabels, hulptekst |
| Inactief | `#3A4756` | Inactieve paginabolletjes |
| Accent | `#4CC9F0` | Sweep, noordpijl, thuispunt-ring, primaire knoppen, voortgang |
| Accent vlak | `#16303B` | Gekozen locatieprofiel |
| Let op | `#FFC94A` | Waarschuwing (locatie geschat) |
| Let op vlak | `#2A2412` | Achtergrond waarschuwingspil |
| Fout | `#FF6B6B` | Geen wifi, verwijderen |
| Succes | `#7BE07B` | Verbonden, postcode gevonden |

Tekst op een accentknop: `#0A0E13`.

## Hoogteschaal (kleur van het vliegtuigicoon)

| Hoogte | Dag | Nacht |
|---|---|---|
| onder 1 km | `#FF8A3D` | `#8A5130` |
| 1 tot 3 km | `#FFC94A` | `#8A7436` |
| 3 tot 6 km | `#7BE07B` | `#467A49` |
| 6 tot 9 km | `#3FC8FF` | `#2C6B85` |
| boven 9 km | `#A99BFF` | `#5F5896` |

## Nachtmodus

| Naam | Hex |
|---|---|
| Achtergrond | `#000000` |
| Ringen | `#171E26` |
| Tekst (callsign, tijd) | `#8E97A3` |
| Gedempt (ringlabels, N, maan) | `#6E7785` |
| Sweeplijn | `#1D3A4A` |
| Paginabolletje actief / inactief | `#4A5462` / `#1F262E` |

Nachtmodus: alleen de ringen van 20 en 40 km, geen sweep-waaier (alleen de lijn), 14 s per omwenteling, callsigns alleen bij de 3 dichtstbijzijnde vliegtuigen, iconen 22 px. Linksboven staat een maantje in plaats van het aantal vliegtuigen.

## Lettertypen en maten

Space Grotesk voor cijfers en titels, Inter voor overige tekst. Kleinste tekst: 15 px. Beide fonts komen van Google Fonts (SIL Open Font License).

| Lettertype | Maat (px) | Waar |
|---|---|---|
| Space Grotesk 600 | 116 | Klok (alleen cijfers en `:`) |
| Space Grotesk 600 | 96 | Temperatuur (cijfers, `°`, `-`) |
| Space Grotesk 600 | 46 | Callsign op detailkaart |
| Space Grotesk 600 | 26 | Statustitels, waarden op detailkaart, naam in de opstartanimatie |
| Space Grotesk 600 | 22 | Schermtitels (Instellingen, In de buurt) |
| Space Grotesk 600 | 20 | Afstand in de lijst |
| Space Grotesk 600 | 18 | N-indicator |
| Space Grotesk 500 | 20 | Tijd en aantal vliegtuigen op de radar |
| Inter 600 | 20 | Waarden op het weerscherm |
| Inter 600 | 18 | Callsigns (radar en lijst), maatschappij, profielnaam |
| Inter 600 | 16 | Knoppen |
| Inter 600 | 15 | Labels, ringlabels, ondertitels, hulptekst |
| Inter 500 | 21 | Datum op de klok |

In het ontwerp komen ook 28, 24, 21, 19 en 17 px voor. Die mogen in de firmware naar de dichtstbijzijnde maat uit deze tabel, om flash te sparen.

## Afmetingen en afspraken

- De radar valt binnen een straal van 180 px vanaf het midden.
- De rand tussen 180 en 240 px is alleen voor: N-indicator (boven), aantal vliegtuigen (linksboven), tijd (rechtsboven) en paginabolletjes (onder).
- Houd minimaal 10 px afstand tot de rand van het ronde scherm.
- Raakvlakken minimaal 48 x 48 px. Bij overlap op de radar kiest een tik het dichtstbijzijnde vliegtuig.
- Hoekradius kaarten 18 px, panelen 20 tot 22 px, knoppen als pil (radius = halve hoogte).
- Knophoogte op het ronde scherm: 48 px.

## Radarscherm

- Afstandsringen op straal 45, 90, 135 en 180 px (10, 20, 30 en 40 km bij bereik 40 km). Ringen 1 tot 3: 1 px. Ring 4: 2 px. Kleur: Lijn sterk.
- Ringlabels: zie de aparte sectie hieronder.
- Noord: "N" in Space Grotesk 600 18 px, wit, gecentreerd, bovenkant y = 24. Daaronder een driehoekje van 12 x 9 px in Accent, bovenkant y = 50.
- Thuispunt: witte stip 8 px met een ring van 20 px doorsnee, 2 px dik, in Accent.
- Sweep: lijn van het midden naar straal 180, 2 px in Accent, plus twee waaiers achter de lijn: 30° met 7% dekking en 12° met 12% dekking. 6 s per omwenteling.
- Vliegtuigicoon: 26 px met callsign, 22 px zonder. Gedraaid naar de vliegrichting, gevuld met de hoogtekleur.
- Callsign: Inter 600 18 px in Tekst, 16 px rechts van het midden van het icoon. Staat het icoon op x = 320 of verder naar rechts, dan komt het label links (rechts uitgelijnd). Dat is de eigen kant van het label.
- Maximaal 4 callsigns tegelijk, voor de dichtstbijzijnde vliegtuigen eerst. Een label is geraakt als het een ringlabel, het thuispunt, een ander label of een ander icoon zou raken, of buiten de ronde schermrand (10 px marge) zou vallen. Is de eigen kant geraakt, dan gaat het label naar de andere kant van het icoon. Zijn beide kanten geraakt, dan gaat de plek naar het volgende vliegtuig, zodat er zoveel mogelijk 4 callsigns staan.
- Callsigns plakken: een vliegtuig dat in de vorige update een callsign had, houdt die, aan dezelfde kant, zolang die kant vrij is. Zo springen de namen niet heen en weer als de vliegtuigen bewegen. Pas als een plek vrijkomt, gaat die naar het dichtstbijzijnde vliegtuig zonder naam.
- Vliegtuigen op de grond worden niet getoond. Ze tellen ook niet mee voor de callsigns en voor het aantal vliegtuigen.
- Tekenvolgorde, van onder naar boven: ringen, sweep, ringlabels, vliegtuigen, callsigns, randinfo (N, noordpijl, aantal, tijd, paginabolletjes).
- Aantal vliegtuigen: vak van 60 x 24 px op (65, 83), icoon 16 px plus getal. Tijd: vak van 60 x 24 px op (355, 83). Beide Space Grotesk 500 20 px in Tekst 2, gecentreerd in het vak.

## Ringlabels

De labels staan onder elkaar op de noordas, onder de N en de noordpijl. Elk label staat gecentreerd op x = 240, net binnen zijn eigen ring. De ring van 10 km heeft geen label.

| Label | Ring (straal) | LVGL-uitlijning | x | y (bovenkant vakje) |
|---|---|---|---|---|
| 40 km | 180 px | `LV_ALIGN_TOP_MID` | 0 | 64 |
| 30 | 135 px | `LV_ALIGN_TOP_MID` | 0 | 109 |
| 20 | 90 px | `LV_ALIGN_TOP_MID` | 0 | 154 |

- Regel: y = 240 − straal + 4. Bij een ander bereik blijven de posities gelijk; alleen de tekst verandert.
- Tekst: Inter 600, 15 px, Gedempt (`#7C8B9C`), gecentreerd.
- Vakje: achtergrond `#0A0E13` met volle dekking (`LV_OPA_COVER`), padding links en rechts 4 px, boven en onder 1 px, radius 4 px. Het vakje is 20 px hoog. "20" en "30" zijn ongeveer 27 px breed, "40 km" ongeveer 54 px (gemeten in de browser; in LVGL kan dat 1 px verschillen).
- Afstand tot de noordpijl (onderkant y = 59): 5 px.
- Nachtmodus: alleen "20" (y = 154) en "40 km" (y = 64), tekst `#6E7785`, vakje `#000000`.
- Scherm "Locatie geschat": alleen "20" en "30", want de pil "Locatie geschat" staat op de plek van "40 km".
- Een vliegtuig wordt boven het ringlabel getekend en mag het tijdelijk deels bedekken. Een callsign mag niet over een ringlabel vallen.

## Meldingen op de radar

Drie meldingen onder het thuispunt. Ze staan op dezelfde plek en wisselen elkaar af: 7d "Geen vliegtuigen in bereik", 7f "Vliegtuigen zoeken" en 7g "Geen gegevens". De radar blijft zichtbaar en de sweep draait door.

### Wanneer welke melding

| Melding | Verschijnt | Verdwijnt |
|---|---|---|
| 7f Vliegtuigen zoeken | Er zijn nog geen gegevens: na het opstarten, na een andere locatie of ander bereik, of zolang de postcode wordt opgezocht. Meteen, zonder wachttijd | Zodra er gegevens zijn, maar minstens 1 s na het verschijnen |
| 7d Geen vliegtuigen in bereik | Ophalen gelukt, maar er vliegt niets binnen het bereik | Zodra er een vliegtuig in bereik is |
| 7g Geen gegevens | Ophalen mislukt of 8 s geen antwoord (de hele poging samen: verbinden, beveiligde verbinding en antwoord; ook als de poging niet op tijd kan worden afgebroken), en er staan geen vliegtuigen (meer) op de radar | Zodra ophalen weer lukt |

- Nooit meer dan één melding tegelijk. Volgorde: geen wifi (7c, eigen scherm), dan 7g, 7f, "Postcode niet gevonden" (het vlak van 7e) en als laatste 7d. De pil "Locatie geschat" bovenaan is een label en mag blijven staan.
- Opflitsen voorkomen: 7f blijft minstens 1 s staan. Komen de gegevens eerder, dan wachten de vliegtuigen tot die 1 s voorbij is.
- Andere locatie of ander bereik: de oude vliegtuigen verdwijnen meteen en 7f begint opnieuw.

### Vliegtuigen zonder nieuwe gegevens

| Tijd sinds de laatste gegevens | Wat je ziet |
|---|---|
| 0 tot 30 s | Alles blijft zoals het is |
| 30 tot 60 s | Vliegtuigen, callsigns en het aantal worden Gedempt (nacht: `#4A5462`) |
| Na 60 s | Vliegtuigen verdwijnen en 7g verschijnt |

Een verkeersvliegtuig legt in 30 s ongeveer 7 km af, dat is 30 px bij een bereik van 40 km. De grenzen passen bij elke 10 s ophalen. Haalt de firmware ooit minder dan eens per 15 s gegevens op, maak de grenzen dan 2 en 4 keer die tussentijd.

### Nieuwe pogingen

- Wachttijd: 10 s, dan 30 s, dan 60 s, daarna steeds 2 min. Begint opnieuw bij 10 s zodra het ophalen gelukt is.
- "Geen antwoord" geldt ook bij een foutcode of een onleesbaar antwoord. De foutcode voor te veel aanvragen (429) hoort bij "Te druk".
- Bij te veel aanvragen: de wachttijd die de dienst opgeeft. Geeft hij niets op, dan 2 min.
- Tijdens een poging blijft 7g staan. Hij wisselt niet naar 7f.

### Teksten

| Melding | Titel | Tweede regel | Knop |
|---|---|---|---|
| 7d | Geen vliegtuigen in bereik | Binnen 40 km is het stil | Bereik vergroten |
| 7f, postcode | Vliegtuigen zoeken | Postcode opzoeken | geen |
| 7f, gegevens | Vliegtuigen zoeken | Binnen 40 km | geen |
| 7f, na 4 s | Vliegtuigen zoeken | Dit duurt langer dan normaal | geen |
| 7g, wifi maar geen internet | Geen gegevens | Geen internet, opnieuw over 30 s | Opnieuw |
| 7g, dienst niet bereikbaar, foutcode of onleesbaar antwoord | Geen gegevens | Geen antwoord, opnieuw over 2 min | Opnieuw |
| 7g, te veel aanvragen | Geen gegevens | Te druk, opnieuw over 2 min | geen, want extra vragen maakt het erger |
| 7g, tijdens een poging | Geen gegevens | Bezig met nieuwe poging | Opnieuw, uitgeschakeld |

- "40 km" is het gekozen bereik.
- Wachttijd onder 1 min: aftellen per seconde ("30 s"). Vanaf 1 min: hele minuten, naar boven afgerond ("2 min").
- De tweede regel past altijd op één regel en is hooguit 280 px breed.

### Maten en posities

Posities zijn het midden van het onderdeel ten opzichte van het midden van het scherm (`LV_ALIGN_CENTER`). Positief is naar rechts en omlaag.

| Onderdeel | x | y | Maat en stijl |
|---|---|---|---|
| Vlak achter de melding | 0 | 105 | 280 x 122 px, radius 24, achtergrondkleur, volle dekking |
| Titel | 0 | 66 | Inter 600 20 px, gecentreerd |
| Titel van 7g | 15 | 66 | Inter 600 20 px |
| Waarschuwingsdriehoek van 7g | -79 | 66 | 22 px, lijn 2 px, 8 px links van de titel |
| Tweede regel | 0 | 91 | Inter 600 15 px, gecentreerd |
| Knop | 0 | 136 | 48 px hoog, radius 24, rand 2 px, Inter 600 16 px. Breedte: 7d 176 px, 7g 130 px |
| Lijn van 7f | 0 | 136 | 156 x 2 px |
| Vliegtuigje van 7f | -78 tot 74 | 136 | Radaricoon, 22 px, koers 90° |

Tekenvolgorde: het vlak ligt boven de ringen en de sweep. De melding ligt daar weer boven.

### Animatie van 7f

- Het vliegtuigje schuift in 20 posities van links naar rechts, 8 px per stap. Daarna is het 2 stappen weg en begint het opnieuw.
- Dag: een stap per 125 ms, een rondje duurt 2,75 s. Nacht: een stap per 250 ms, een rondje duurt 5,5 s.
- Staart: 4 stukjes van 8 x 2 px achter het vliegtuigje. Het eerste begint 12 px links van het midden van het vliegtuigje. Stukjes buiten de lijn vallen weg.
- Per stap verandert een strook van ongeveer 60 x 22 px.

### Kleuren

| Onderdeel | Dag | Nacht |
|---|---|---|
| Vlak | Achtergrond `#0A0E13` | `#000000` |
| Titel 7d en 7f | Wit `#FFFFFF` | `#8E97A3` |
| Titel en driehoek 7g | Let op `#FFC94A` | `#8A7436` |
| Tweede regel | Gedempt `#7C8B9C` | `#6E7785` |
| Knop: vlak, rand, tekst | `#121922`, `#2E3B4A`, `#E8EEF5` | `#000000`, `#4A5462`, `#8E97A3` |
| Knop uitgeschakeld: tekst | `#7C8B9C` | `#4A5462` |
| Lijn van 7f | `#1F2A36` | `#1F262E` |
| Vliegtuigje van 7f | `#E8EEF5` | `#8E97A3` |
| Staart, van voor naar achter | `#4CC9F0`, `#3C9AB9`, `#2B6C82`, `#1A3D4A` | `#6E7785`, `#525964`, `#373C42`, `#1C1E21` |

### Aantal vliegtuigen linksboven

- Onbekend (tijdens 7f en 7g): alleen het icoon van 16 px in Gedempt, gecentreerd in het vak, zonder getal. Een 0 betekent echt dat er niets vliegt.
- In de nacht staat daar altijd het maantje. Er verandert dan niets.

## Paginabolletjes

- Drie raakvlakken van 48 x 48 px naast elkaar, linksboven op (168, 428).
- Actief: pil van 20 x 8 px, radius 4, wit. Inactief: stip van 8 px in Inactief.
- Volgorde: radar, klok, weer.

## Overige schermen

- Detailkaart: vier vakken van 153 x 92 px in een raster van 2 x 2, tussenruimte 10 px, linksboven op (82, 192). Sluitknop: ronde knop van 48 px in Vlak, bovenaan in het midden.
- Lijst: precies 5 rijen van 60 px hoog, 320 px breed, vanaf y = 114. Schuifbalk als boog langs de rechterrand.
- Instellingen: locatieprofiel met pijltjes links en rechts (48 px) en de naam ertussen. Bereik: keuze uit 20, 40 en 80 km. Helderheid: min en plus (48 px) met balk van 10 px hoog.
- Klok: secondenboog op straal 200 px, 4 px dik, zonder losse stip.

## Opstartanimatie

Speelt één keer als het apparaat aangaat. Een vliegtuig laat de radar ontstaan. Er zijn twee animaties en de gebruiker kiest zelf. Voorbeelden, losse beelden en het vliegtuig als SVG staan in `docs/design/opstartanimatie/`.

### Keuze van de gebruiker

De keuze staat op de instelpagina op de telefoon (radar.local), niet op het apparaat zelf.

| Optie | Wat er gebeurt |
|---|---|
| Thuiskomen (standaard) | Vliegtuig tekent de buitenring, nadert in steeds kleinere bochten en landt op het thuispunt. 3,95 s |
| Gevonden | De sweep vindt een stipje, dat blijkt een vliegtuig. Het vliegt over het midden en laat de radar achter. 3,2 s |
| Willekeurig | Elke start een van de twee |
| Uit | Meteen het lege radarscherm |

Er is ook een veld "Naam in beeld", maximaal 12 tekens, mag leeg blijven. Bij Thuiskomen wordt dat de regel "Welkom, [naam]". Bij Gevonden krijgt het ontdekte vliegtuig de naam als callsign, in hoofdletters. Is het veld leeg, dan vervallen die teksten.

### Regels voor beide

- Reken met verstreken tijd in milliseconden, niet met beeldnummers. Een traag beeld slaat dan een stap over en de animatie duurt nooit langer.
- Ontworpen op 12 beelden per seconde. Meer mag, het wordt dan vloeiender.
- Het laatste beeld is precies het lege radarscherm: ringen, thuispunt, N en noordpijl.
- Een tik op het scherm slaat de animatie over en springt naar het laatste beeld.
- Wifi verbinden start tegelijk met de animatie, zodat de wachttijd deels verborgen is.
- De schermverlichting gaat pas aan als het eerste beeld klaarstaat.
- Kleurovergangen gaan in 4 vaste stappen, zonder doorzichtigheid.

### Vliegtuig

- Eigen bovenaanzicht, twee vormen: recht en hellend in een bocht naar rechts. Thuiskomen gebruikt de hellende vorm in alle bochten.
- Vaste formaten: 32, 48, 64, 80, 96 en 120 px. Koers in stappen van 5 graden.
- Vooraf gemaakte plaatjes, 4 bits per pixel met een palet van 16 kleuren inclusief doorzichtigheid (`LV_IMG_CF_INDEXED_4BIT`). Thuiskomen 153, Gevonden 24, samen 177 plaatjes en ongeveer 0,5 MB. In 16 bits kleur met doorzichtigheid is dat ongeveer 2,9 MB.
- De nachtversie gebruikt dezelfde pixels met een ander palet.
- Navigatielichten zijn losse stipjes van 6 px (bij 96 px): rood `#FF6B6B` links, groen `#7BE07B` rechts. Per 8 beelden 3 aan en 5 uit.

### Spoor en ringen

- Spoor: 6 stukjes, elk 1/12 s lang, 2 px. Van Accent in gelijke stappen naar de achtergrond. Op de buitenring naar Lijn sterk, zo wordt het spoor de ring.
- Een ring gaat open vanaf het punt waar het vliegtuig hem passeert, naar twee kanten tegelijk, in 0,42 s. De twee uiteinden zijn Accent (26° lang, 2 px) en doven daarna in 3 stappen naar Lijn sterk.
- Hoeken: 0° is noord, met de klok mee.

### Tijdlijn Thuiskomen

| Start (s) | Duur (s) | Onderdeel | Van | Naar | Easing |
|---|---|---|---|---|---|
| 0,00 | 0,39 | Vliegtuig 96 px vliegt aan, koers 270° | (470, 419), 420 px/s | (240, 419), 760 px/s | gelijkmatig versnellen |
| 0,39 | 1,48 | Rondje over de buitenring, straal 179 | 180° | 540° | lineair, 760 px/s |
| 0,39 | 1,48 | Buitenring wordt getekend door het spoor | 0° lang | 360° lang | volgt het vliegtuig |
| 0,55 | 0,30 | "Flight Radar", y = 207 (zonder naam y = 224) | achtergrond | wit | 4 stappen |
| 0,65 | 0,30 | "Welkom, [naam]", y = 245 | achtergrond | Tekst 2 | 4 stappen |
| 1,85 | 0,25 | Beide teksten uit | kleur | achtergrond | 4 stappen |
| 1,87 | 1,54 | Naderen en landen, zie route | 760 px/s | 160 px/s | gelijkmatig vertragen |
| 2,08 | - | Formaat van het vliegtuig | 96 px | 80 px | sprong |
| 2,33 | - | Formaat | 80 px | 64 px | sprong |
| 2,64 | - | Formaat | 64 px | 48 px | sprong |
| 3,03 | - | Formaat | 48 px | 32 px | sprong |
| 2,12 | 0,42 | Ring 135 gaat open vanaf 241° | 0° | 360° | ease-out |
| 2,26 | 0,42 | Ring 90 gaat open vanaf 281° | 0° | 360° | ease-out |
| 3,20 | 0,42 | Ring 45 gaat open vanaf 180° | 0° | 360° | ease-out |
| 3,41 | - | Vliegtuig weg, thuispunt aan | uit | aan | sprong |
| 3,41 | 0,25 | Kringetje rond het thuispunt | straal 14 | 20, 26, weg | 3 stappen |
| 3,50 | 0,25 | Streepje van 50 px naar het noorden | y = 222 | y = 62 | 3 stappen |
| 3,66 | 0,25 | N en noordpijl | achtergrond | wit en Accent | 4 stappen |
| 3,95 | - | Einde, over naar het volgende scherm | | | |

Route van het naderen (alles met de klok mee, vloeiend aan elkaar): halve cirkel met straal 117,5 en midden (240, 301,5), dan een kwart cirkel met straal 96 en midden (240, 280), dan een halve cirkel met straal 48 en midden (288, 280), dan 40 px recht naar het noorden tot (240, 240).

### Tijdlijn Gevonden

| Start (s) | Duur (s) | Onderdeel | Van | Naar | Easing |
|---|---|---|---|---|---|
| 0,00 | 1,00 | Stipje van 8 px op (402, 169) knippert | aan | 0,17 s aan, 0,33 s uit | sprong |
| 0,10 | 0,30 | "Flight Radar", y = 318 | achtergrond | wit | 4 stappen |
| 0,33 | 1,00 | Sweeplijn met 3 naloop-lijnen, 7° uit elkaar | 296° | 130° | lineair, 194° per s |
| 1,08 | 0,25 | Sweep dooft uit | kleur | achtergrond | 4 stappen |
| 1,00 | 0,25 | Kringetje rond het stipje | straal 24 | 32, 40, weg | 3 stappen |
| 1,00 | 1,75 | Vliegtuig vertrekt, zie route | 90 px/s | 480 px/s | gelijkmatig versnellen |
| 1,08 | 0,17 | Naam als callsign, 28 px boven het vliegtuig | achtergrond | Tekst | 4 stappen |
| 1,70 | - | Callsign weg | Tekst | weg | sprong |
| 1,35 | 0,25 | "Flight Radar" uit | wit | achtergrond | 4 stappen |
| 1,25 | - | Formaat van het vliegtuig | 32 px | 48 px | sprong |
| 1,51 | - | Formaat | 48 px | 64 px | sprong |
| 1,73 | - | Formaat | 64 px | 80 px | sprong |
| 1,91 | - | Formaat | 80 px | 96 px | sprong |
| 2,26 | - | Formaat | 96 px | 120 px | sprong |
| 1,45 | 0,42 | Ring 135 gaat open vanaf 51° | 0° | 360° | ease-out |
| 1,67 | 0,42 | Ring 90 gaat open vanaf 50° | 0° | 360° | ease-out |
| 1,84 | 0,42 | Ring 45 gaat open vanaf 50° | 0° | 360° | ease-out |
| 1,99 | 0,25 | Thuispunt aan, met kringetje | uit | aan | sprong |
| 2,48 | 0,42 | Buitenring gaat open vanaf 230° | 0° | 360° | ease-out |
| 2,65 | 0,25 | Streepje van 50 px naar het noorden | y = 222 | y = 62 | 3 stappen |
| 2,82 | 0,25 | N en noordpijl | achtergrond | wit en Accent | 4 stappen |
| 3,20 | - | Einde, over naar het volgende scherm | | | |

Route: bocht naar links met straal 50 en midden (364, 201), van koers 320° naar 230° (klaar op 1,53 s), daarna recht over (240, 240) het scherm uit.

### Nachtversie

Zelfde tijdlijnen, met de kleuren uit "Nachtmodus". Spoor, sweep en uiteinden van de ringen in `#1D3A4A`, romp `#8E97A3`, vleugels `#6E7785`. Navigatielichten branden vast in `#8A5130` en `#467A49`. Alleen de ringen op 90 en 180 px, geen naloop-lijnen, geen kringetje bij het thuispunt en geen noordpijl.

De klok moet bij het opstarten de tijd al weten. Is de tijd onbekend, speel dan de dagversie op de laatst ingestelde helderheid.

### Wat er daarna komt

| Situatie | Volgend scherm | Overgang |
|---|---|---|
| Wifi verbonden | Radar | Sweep start op 0° (noord), daarna ringlabels, randinfo en vliegtuigen |
| Nog geen wifi | Verbinden met wifi | 1,1 s, zie hieronder |
| Nieuw apparaat | QR-code | 1,1 s, zie hieronder |

Stappen van 1/12 s, vanaf het laatste beeld van de animatie:

| Stap | Beide | Verbinden | QR-code |
|---|---|---|---|
| 0 tot 1 | N, noordpijl en ring van het thuispunt doven | | |
| 1 tot 4 | Ringen 45, 90 en 135 doven een voor een | | |
| 2 tot 4 | Buitenring groeit: straal 186, 193, 200 | 3, 4, 5 px, naar Vlak 2 | naar Lijn |
| 2 tot 5 | Thuispunt schuift omhoog | naar y = 190, wordt de stip van het wifi-teken | naar y = 185 |
| 5 tot 7 | | | Stip groeit uit tot wit vlak: 44, 116, 184 px |
| 6 tot 10 | | Boogjes van het wifi-teken, van klein naar groot | Stap 8 hoekblokken, stap 9 de hele code |
| 7 | | Draaiende boog begint, groeit van 15° naar 90° | |
| 6 tot 13 | | Teksten in 4 kleurstappen | Teksten in 4 kleurstappen, vanaf stap 8 |

### Belasting voor het bord

Geschat, nog niet gemeten.

- Thuiskomen: gemiddeld. Het vliegtuig is hooguit 96 px, ongeveer 4% van het scherm. Verder veranderen alleen korte boogjes. Te zwaar? Koers in stappen van 10 graden halveert de plaatjes.
- Gevonden: gemiddeld, met de sweep als zwaarste deel. Te zwaar? Laat twee van de drie naloop-lijnen weg.
- Teken nooit een hele ring opnieuw als er maar een stukje verandert.

## Aandachtspunten voor LVGL

- Lijndiktes zijn hele pixels. Gebruik geen 1,5 px.
- Een boog kan niet gestippeld worden. Gebruik doorgetrokken lijnen.
- De sweep-waaier is een boog met de dikte van de straal en een lage dekking. Hij ververst een groot deel van het scherm. Reken op ongeveer 10 stappen per seconde, dit is nog niet gemeten.
- De grote fonts (116 en 96 px) hebben alleen cijfers en een paar tekens nodig.

## Afbeeldingen van de schermen

De ontwerpen staan als PNG en GIF in `docs/design/schermen/`. De opstartanimatie staat in `docs/design/opstartanimatie/`. Het zijn ontwerpen en geen foto's van het apparaat.
