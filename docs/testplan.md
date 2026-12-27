# Testplan – testbuild december 2026

Versies: **remote 0.7.24**, **wand 0.2.13**, **app 0.11.39**, **dock 0.2.0**.
Bijwerken: HACS (app, "bèta tonen") → Home Assistant herstarten → NOIR Builder → Remote / Wand → Bijwerken (Test).

Vink af wat werkt; noteer bij een fout wat je deed, wat je zag, en zo mogelijk een schermfoto of log.

## 1. Laadscherm in de dock (remote)

| # | Stap | Verwacht | OK? |
|---|------|----------|-----|
| 1.1 | Remote aan, scherm aan, zet hem in de dock | Binnen ~1 s het laadscherm: ring met %, "Opladen · xx%" | |
| 1.2 | Kijk naar de ring | De ring "ademt" (pulseert) zolang hij laadt | |
| 1.3 | Remote met scherm uit (na de time-out) in de dock zetten | Scherm gaat aan met het laadscherm | |
| 1.4 | Tik op het laadscherm | Laadscherm gaat weg, normale remote | |
| 1.5 | Haal hem uit de dock | Laadscherm gaat weg (bij een volle batterij kan dat ~1 min duren) | |
| 1.6 | Laat hem in de dock tot vol | Ring staat stil, tekst **Vol** | |
| 1.7 | Home Assistant → noir-remote | Nieuwe sensoren **Charger** en **Charging**: aan in de dock, uit eruit | |
| 1.8 | (optioneel) Lege remote (slaapt diep) in de dock | Wordt meteen wakker en toont het laadscherm | |

## 2. Thermostaat (remote en wand)

| # | Stap | Verwacht | OK? |
|---|------|----------|-----|
| 2.1 | Open het thermostaatscherm | Wit bolletje op de ring bij de ingestelde temperatuur | |
| 2.2 | Druk één keer op + | Temperatuur +0,5° (niet meer 0,1°) | |
| 2.3 | Sleep het bolletje over de ring | Getal loopt mee in halve graden; 7 → 20° in één veeg | |
| 2.4 | Laat los, wacht 2 s | Home Assistant toont de nieuwe temperatuur; de CV reageert | |
| 2.5 | Sleep op de ring | Er wordt **niet** naar een ander scherm geveegd | |
| 2.6 | Hetzelfde op de wand | Werkt ook op het wandpaneel | |
| 2.7 | Thermostaattegel op Home | Toont de nieuwe temperatuur | |

## 3. Spraak: tv-bron (app 0.11.37)

Eerst: Instellingen → Systeem → Logboeken → NOIR Remote debug aan, integratie herladen.

| # | Stap | Verwacht | OK? |
|---|------|----------|-----|
| 3.1 | Kijk in het log | Regel `NOIR voice: TV sources by voice: …` met o.a. PS5 | |
| 3.2 | "Okay Nabu, zet de tv op PS5" (tv aan) | Tv schakelt naar PS5; antwoord "Ik zet de tv op PS5" | |
| 3.3 | Zelfde met de tv uit | Tv gaat aan en daarna naar PS5 | |
| 3.4 | "Okay Nabu, zet de tv op playstation vijf" | Ook PS5 | |
| 3.5 | "Okay Nabu, speel doe maar" | Muziek start snel en blijft doorspelen | |

Werkt 3.2 niet: stuur de Assist-debug (spraakherkenning + "Lokaal verwerkt") en de log-regel van 3.1.

## 4. Wandpaneel algemeen (wand 0.2.11)

| # | Stap | Verwacht | OK? |
|---|------|----------|-----|
| 4.1 | Bijwerken naar 0.2.11 | Start normaal, geen crash | |
| 4.2 | Spat bekijken (een paar minuten) | Handen geen strepen, geen crash | |
| 4.3 | Muziek-, lampen-, Home-tegels | Werken zoals voorheen | |

## 5. Dock (eerste versie, firmware 0.1.0)

Let op: hiermee gaat de OpenRemote-firmware van de dock af (terugzetten kan altijd via OpenRemote Studio).
Eerste keer via USB flashen: `https://ronsone.github.io/Noir_Remote/firmware/dock/beta/firmware.factory.bin`
met ESPHome Web (web.esphome.io) → Connect → Install. Lukt de verbinding niet: BOOT ingedrukt houden, RESET tikken,
BOOT loslaten.

| # | Stap | Verwacht | OK? |
|---|------|----------|-----|
| 5.1 | Flashen via USB | Gelukt | |
| 5.2 | Wifi-netwerk **noir-dock setup** → je wifi kiezen | Dock komt op je wifi | |
| 5.3 | Home Assistant → Apparaten | "NOIR Dock" gevonden → toevoegen | |
| 5.4 | Druk op de knop van de dock | Sensor "Button" gaat even aan in HA | |
| 5.5 | Ontwikkelhulpmiddelen → Acties → `esphome.noir_dock_noir_ir_nec` met het adres en commando van je tv (aan/uit, staat in de NOIR Builder bij TV) | Tv reageert | |
| 5.6 | Zelfde van een paar meter afstand / van opzij | Bereik is goed | |
| 5.7 | `esphome.noir_dock_noir_rf_learn`, binnen 15 s een knop van een 433 MHz-afstandsbediening indrukken | In HA → Ontwikkelhulpmiddelen → Gebeurtenissen (luister naar `esphome.noir_dock_rf`) komt een gebeurtenis met `timings` | |

## 6. Dock gekoppeld (remote 0.7.24, wand 0.2.13, app 0.11.39, dock 0.2.0)

Eerst: dock bijwerken naar 0.2.0 (Home Assistant → NOIR Dock → Firmware → Installeren), app bijwerken + herstarten.

| # | Stap | Verwacht | OK? |
|---|------|----------|-----|
| 6.1 | NOIR Builder → TV | Onder "Aanzetten en toetsen": **Infrarood via** – Alleen remote / Alleen dock | |
| 6.2 | Kies **Alleen dock**, Opslaan. Remote **niet** op de tv richten, tv aan/uit | Tv reageert (de dock zendt) | |
| 6.3 | Kies **Alleen dock**, Opslaan, tv-toetsen proberen (d-pad, Home) | Werkt vanaf elke plek in de kamer, zonder haperen | |
| 6.4 | Wandpaneel → TV → aan/uit | Tv reageert via de dock | |
| 6.5 | Tv helemaal uit (stekker 1 min eruit en terug), "Okay Nabu, zet de tv op PS5" | Tv gaat aan via de dock en daarna naar PS5 | |
| 6.6 | Home Assistant → Logboeken (debug NOIR Remote) | `NOIR Dock: token sent` | |
| 6.7 | Dock even zonder stroom, tv-toets op de remote | Tv reageert niet (dock uit) – geen vastloper; daarna dock terug → werkt weer | |

## 7. Remote via de dock – wifi uit (remote 0.8.0, dock 0.3.0, app 0.11.41)

Eerst: dock 0.3.0 via USB of Home Assistant, app bijwerken + herstarten, remote bijwerken. Builder → Remote → **Eco**.

| # | Stap | Verwacht | OK? |
|---|------|----------|-----|
| 7.1 | Remote 1–2 min laten liggen (niet in de dock) | Log: `Wi-Fi off - the dock carries it`; in Home Assistant wordt de remote "niet beschikbaar" (zo hoort het) | |
| 7.2 | Lamp aan/uit op de remote | Lamp schakelt (via de dock) | |
| 7.3 | Lamp met de hand of in HA schakelen, scherm remote aan | Remote toont de nieuwe stand binnen ~3 s | |
| 7.4 | Tv-toets, muziek, scène | Werkt als altijd | |
| 7.5 | In de Builder iets wijzigen + Opslaan, remote-scherm aan | Remote haalt de nieuwe instellingen op ("Screens updated") | |
| 7.6 | Dock stekker eruit, lamp proberen | Na 2 mislukte pogingen gaat de wifi weer aan; daarna werkt het via wifi | |
| 7.7 | Builder → **Full** | Wifi blijft aan, alles als vroeger | |
| 7.8 | Accu: een dag in Eco laten liggen | Accu loopt duidelijk minder hard leeg dan eerst | |
| 7.9 | Eco, uit de dock, 2 min niet aanraken (scherm al uit) | Remote slaapt (diepe slaap); knoppen doen tot de eerste druk niets | |
| 7.10 | Eén toets indrukken | Remote start binnen ~2 s, scherm aan, **zonder wifi** (geen streepjes); lamp schakelen werkt via de dock | |
| 7.11 | Slapende remote in de dock zetten | Remote wordt wakker, laadscherm, wifi aan | |
| 7.12 | Remote slaapt en reageert niet op een toets | Melden! (dan wordt hij pas wakker in de dock of met reset) | |
| 7.13 | Leg de remote stil neer tot hij slaapt (2 min), pak hem dan op zonder een toets | Hij wordt wakker zoals bij een toets (wifi blijft uit in Eco) | |
| 7.14 | Leg hem op een tafel waar je tegen stoot | Een stoot mag hem wekken; liggend gaat hij na 2 min weer slapen | |
