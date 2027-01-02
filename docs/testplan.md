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

## 8. TV-knop en IPTV-zenderlijst (remote 0.8.3, app 0.11.46)

Eerst: app bijwerken + Home Assistant herstarten, remote bijwerken. Builder → TV → **5 · IPTV-zenderlijst**: kies de bron
TiviBro, druk op **Favorieten uit TiviBro** (sinds app 0.11.53; de ZIP-upload is weg), eventueel volgorde aanpassen, **Opslaan**.

Bewezen vóór deze build (handmatig op de LG OLED65B56LA, TiviBro 0.5.10382, TiviBro al open): `system.launcher/launch`
met `{"open":{"action":"channel","key":"x873"}}` zapt 2 van 2 keer; CH+/CH- werken in TiviBro. **Al het andere hieronder is
nog niet getest.**

| # | Stap | Verwacht | OK? |
|---|------|----------|-----|
| 8.1 | Remote: Home → TV (tv uit of op een onbekende bron) | Meteen het bedieningsscherm "TV": D-pad en OK gaan naar de tv, geen keuzescherm ertussen | |
| 8.2 | Op dat scherm "Bronnen" of Terug lang | Het bronnenscherm | |
| 8.3 | (vervallen: ZIP-upload is weg, zie 8.35) | | |
| 8.4 | (vervallen) | | |
| 8.5 | Builder: zender omhoog/omlaag/slepen, × , Opslaan | De remote toont dezelfde volgorde | |
| 8.6 | **Via Home Assistant** (Ontwikkelaarshulpmiddelen → Acties): `noir_remote.iptv_zap` met `stream_id: 873` | Tv springt naar die zender | |
| 8.7 | Zelfde actie met een stream_id die níet in de lijst staat | Tv doet niets; logboek: `stream ... is not in the channel list - ignored` | |
| 8.8 | Remote: TV → bron TiviBro (TiviBro open) | De zenderlijst; logo's verschijnen terwijl je scrolt | |
| 8.9 | Een zender tikken | Tv springt erheen; de zender krijgt de accentkleur (laatst gekozen) | |
| 8.10 | D-pad omhoog/omlaag (ook vasthouden), OK | Ring loopt door de lijst en scrolt mee; OK zapt | |
| 8.11 | Links/rechts in de lijst | Springt 5 zenders | |
| 8.12 | Terug (kort) in de lijst | Het bronnenscherm | |
| 8.13 | CH+ / CH- (in de lijst, én op Home terwijl de tv op TiviBro staat) | Volgende/vorige zender van **jouw** lijst, met hetzelfde directe commando | |
| 8.14 | **TiviBro dicht** (andere app open op de tv), zender tikken | TiviBro opent en speelt die zender (TiviBro's documentatie zegt dat dit werkt; niet getest) | |
| 8.15 | **Tv uit**, zender tikken | Tv gaat aan, Home Assistant wacht tot hij er is (max. 30 s), dan de zender | |
| 8.16 | Tv uit en stekker eruit, zender tikken | Na ~30 s melding "TV niet bereikbaar" op de remote | |
| 8.17 | **Eco** (wifi uit, via de dock): lijst openen, scrollen, zappen | Lijst staat er meteen (zit in de opgeslagen instellingen); logo's komen via de dock (iets trager); zappen werkt | |
| 8.18 | Eco, remote slaapt en wordt wakker, lijst openen | Lijst is er meteen, logo's komen opnieuw via de dock | |
| 8.19 | Wandpaneel: TV → TiviBro | Dezelfde lijst, groter | |
| 8.20 | Remote 0.8.4: TiviBro-scherm openen | D-pad bedient je favorieten (ring beweegt), lijst helder | |
| 8.21 | Toets 45 lang indrukken (>0,5 s) en loslaten | Popup "Bedient tv", lijst gedimd; pijlen, OK, Terug en CH+/- gaan naar TiviBro op de tv; muis gaat níet open | |
| 8.22 | Nog eens 45 lang | Popup "Bedient remote", lijst weer helder, D-pad op de favorieten | |
| 8.23 | 45 kort / 2x kort op het TiviBro-scherm | Muis / toetsenbord zoals altijd | |
| 8.24 | In "Bedient tv" naar Bronnen en weer TiviBro | Begint weer op de favorieten | |

### TiviBro-lijsten (remote 0.8.5, app 0.11.49)

| # | Stap | Verwacht | ✓ |
|---|---|---|---|
| 8.25 | TiviBro op de tv: Instellingen > Telefoonapp en webeditor > Verbinding telefoonapp aan, dan De TiviBro-app koppelen | Code van 12 tekens op de tv | |
| 8.26 | Builder > TV > IPTV > Lijsten van TiviBro: adres van de tv + code, Koppelen | "Gekoppeld met …" met het aantal lijsten en zenders | |
| 8.27 | Verkeerde code | "Verkeerde code", niets gekoppeld | |
| 8.28 | Remote: TiviBro-scherm, knop Lijsten (rechtsonder, op de plek van Thuis) | Lijsten zoals in TiviBro gefilterd, Favorieten bovenaan | |
| 8.29 | Lijst openen (tik of OK) | Zenders met nummer; grote lijst: per 50, onderaan "Meer…" | |
| 8.30 | Zender kiezen | TiviBro speelt hem (ook als TiviBro dicht was) | |
| 8.31 | Terug in een lijst / in Lijsten | Lijst → Lijsten → je eigen zenders → Bronnen | |
| 8.32 | Tv uit, zender uit een lijst kiezen | Tv gaat aan, TiviBro speelt hem; lukt het niet: korte melding | |
| 8.33 | Eco (via de dock) | Lijsten laden en zappen werkt ook | |
| 8.34 | Home Assistant herstarten | Koppeling en laatste lijsten blijven; niets van de sleutel in de repo of de remote-config | |

### Favorieten uit TiviBro (app 0.11.53 – de ZIP-upload is weg)

| # | Stap | Verwacht | OK |
|---|------|----------|----|
| 8.35 | Builder > TV > IPTV: **Favorieten uit TiviBro** (TiviBro open op de tv) | Je favorieten in de volgorde van TiviBro, met logo's; "N zenders geladen – druk op Opslaan" | |
| 8.36 | Opslaan, op de remote de bron TiviBro | Dezelfde tegels met de logo's van je nieuwe provider; geen oude logo's | |
| 8.37 | Tik een zender | TiviBro springt naar die favoriet | |
| 8.38 | Een favoriet zonder logo in TiviBro | Alleen de naam, geen fout | |
| 8.39 | Lijst wissen + Opslaan | Lijst en logo's weg op Builder en remote | |
| 8.40 | Builder > TV > IPTV | Geen knop ZIP uploaden meer; zonder koppeling alleen het koppelen van TiviBro | |
| 8.41 | Remote 0.8.7: bron TiviBro | Favorieten als tegels met alleen het logo, 3 naast elkaar; zonder logo: de naam in de tegel | |
| 8.42 | D-pad op de tegels | Omhoog/omlaag = een rij, links/rechts = een tegel; OK zapt; streepje onder de zender die aan staat | |

## 9. TV-tegel, terug na slapen, eigen plaatjes (remote 0.8.8)

| # | Stap | Verwacht | OK |
|---|------|----------|----|
| 9.1 | Tv uit, tik de TV-tegel | Tv gaat aan, het scherm met de bronnen (PS5, Switch, TiviBro …) staat open | |
| 9.2 | D-pad, OK en Terug op dat scherm | Bedienen de tv (niet de ring op de remote) | |
| 9.3 | Houd toets 45 vast en laat los | Melding "Bedient remote"; nu kiest de D-pad een bron op de remote; nog eens = "Bedient tv" | |
| 9.4 | Eén keer kort op 45 | Nog steeds het muisscherm | |
| 9.5 | Home 1x / 2x snel op het bronnenscherm | 1x = Home van de tv, 2x = Home van de remote | |
| 9.6 | Eco: laat de remote op het bronnen- of TiviBro-scherm liggen tot hij slaapt (2 min), druk een toets | Hij komt terug op hetzelfde scherm, niet op Home; ook "Bedient tv/remote" is onthouden | |
| 9.7 | Eco, eigen tegelplaatjes en achtergrond: laat hem slapen, maak wakker (wifi blijft uit) | Na een paar seconden zijn je eigen plaatjes er weer, zonder opnieuw synchroniseren in HA | |
| 9.8 | Uit de dock halen, aan/uit-knop (volle herstart) | Begint gewoon op Home | |
| 9.9 | App 0.11.54: tegel- of bronplaatje met een breed logo | Het hele logo zichtbaar boven de naam, op zwart; niets afgesneden. Achtergrond vult nog steeds het hele scherm | |
| 9.10 | Builder-voorbeeld van die tegel | Ziet er net zo uit als op de remote | |
| 9.11 | Remote 0.8.9, TiviBro op de tv, "Bedient tv": OK kort | Gewoon OK (serie start), zoals eerst | |
| 9.12 | OK vasthouden (langer dan een halve seconde) | TiviBro opent de opties, de serie start niet. Werkt dit niet: zeg of de tv-IR van de remote of van de dock komt | |
| 9.13 | Dock 0.3.1 (eerst de dock bijwerken via Builder > Updates), remote 0.8.10, IR via de dock: OK vasthouden in TiviBro | Opties openen, de serie start niet (zelfde als via de remote) | |
| 9.14 | Remote 0.8.11, app 0.11.55, met dock: Instellingen op de remote (omlaag scrollen) | "TV-infrarood" met Remote / Dock; de huidige keuze heeft een rand | |
| 9.15 | Tik Dock (of Remote) | Melding "TV-infrarood: Dock"; de tv-knoppen gaan meteen via die zender; NOIR Builder > TV toont dezelfde keuze | |
| 9.16 | Zonder dock | Geen keuze TV-infrarood op Instellingen | |

## 10. Temperatuursensor wandpaneel (wand 0.2.14)

| # | Stap | Verwacht | OK |
|---|------|----------|----|
| 10.1 | Wand online bijwerken naar 0.2.14 | Update loopt tot het eind; het paneel start gewoon | |
| 10.2 | Home Assistant > Apparaten > noir-wall | Twee nieuwe sensoren: Temperature en Humidity, met een waarde (elke minuut nieuw) | |
| 10.3 | Touchscreen | Werkt als voorheen (zelfde bus) | |
| 10.4 | App 0.11.57: Builder > Updates, wandpaneel bijwerken (Mute staat uit) | Mute gaat vanzelf aan tijdens de update en daarna weer uit; de melding noemt noir-wall, niet "de remote" | |
| 10.5 | noir-wall > Diagnose | "Free internal memory" en "Largest internal block" met waarden | |
| 10.6 | App 0.11.58: wandpaneel bijwerken via Builder | Logboek noir-wall toont `http://<HA-ip>:8123/api/noir_remote/fw/wall/...` in plaats van github.io; HA-log "NOIR firmware mirror: ... ready"; update loopt tot het eind | |
| 10.7 | Na een paar uur: noir-wall > Diagnose | Free internal memory / Largest internal block blijven ongeveer gelijk (zakken ze steeds verder: lek) | |
| 10.8 | Wand 0.2.15: noir-wall > Configuratie > Temperature correction op -1,0 | Temperature is binnen een minuut 1 graad lager; blijft zo na herstart | |
| 10.9 | Remote 0.8.12 / wand 0.2.15: thermostaatscherm | Onder de draaiknop drie knoppen Thuis 20°, Eco 18°, Uit 7°; tik = meteen die temperatuur op de CV | |
| 10.10 | App 0.11.58: Builder > Airco, een airco met bediening "Infrarood: Mitsubishi Heavy" | In HA verschijnt climate "NOIR Airco <naam>"; aan/uit, stand, temperatuur, ventilator en swing vanuit HA gaan via de dock naar de airco | |
| 10.11 | Remote/wand: airco-tegel op die climate-entiteit zetten | Bediening vanaf remote en wandpaneel gaat via HA en de dock | |
| 10.12 | Remote 0.8.13 / wand 0.2.16: "Alles uit" (ook na wakker worden uit slaap) | TV gaat uit (via HA als de tv een entiteit heeft), lampen uit, CV naar 7 °C, airco uit | |
| 10.13 | Thermostaatscherm + tegel | Groot = gemeten kamertemperatuur, klein = "Ingesteld 20,5°"; bij - / + / draaien even de ingestelde groot, na ~2,5 s weer de gemeten | |
| 10.14 | Thermostaat (SAT) staat op Uit; op remote/wand temperatuur of Thuis/Eco kiezen | Thermostaat gaat naar Verwarmen met die temperatuur | |
| 10.15 | Builder > Airco > 2 Slim verwarmen: sensoren kiezen, Aan, Opslaan | sensor.noir_slim_verwarmen toont wat hij doet (bijv. "airco", "buiten venster") | |
| 10.16 | In het venster, kamer >1° te koud | Airco verwarmt + CV erbij ("airco + CV"); bij <0,3° te koud CV weer 7 | |
| 10.17 | Thuis op de remote buiten het venster | Vandaag begint het venster nu (status niet meer "buiten venster") | |
| 10.18 | Uit op de remote in het venster | Airco uit, CV 7, rest van de dag geen venster | |
| 10.19 | Airco-kaart in HA | Toont de kamertemperatuur van de gekozen kamersensor | |
| 10.20 | Wand: thermostaatscherm met slim verwarmen aan | Links de knop, rechts Wie werkt (CV / Airco licht op), Temperatuur, Regeling; bovenregel bijv. "Slim · Airco verwarmt" | |
| 10.21 | Wand/remote: - / + of Thuis / Eco terwijl de airco verwarmt | "Ingesteld" toont het doel van de regeling (niet 7°); de regeling neemt het over voor vandaag | |
| 10.22 | Wand: Regeling Verwarmen / Koelen / Slim | Knop licht op; Verwarmen = alleen CV, Koelen = airco koelt, Slim = goedkoopste | |
| 10.23 | Wand: tik op Airco | Het airco-scherm opent (ventilator, swing) | |
| 10.24 | Builder Airco › 2: Weg tot = morgen | Bovenregel "Weg tot dd-mm", CV 12°, airco uit; op de terugkomdag vanaf 10:00 opwarmen | |
| 10.25 | Wand: Regeling › Weg aan, daarna Thuis op de remote | Weg licht op, CV 12°; Thuis zet Weg uit en verwarmt meteen | |
| 10.26 | Slim, kamer > 1° te koud, airco verwarmt | Airco op doel + 2° en ventilator 4; vanaf 0,3° onder het doel: doel en ventilator Auto | |
| 10.27 | Slim, kamer op het doel (20°) | Airco uit, bovenregel "Slim · Warm genoeg"; bij 19,5° weer aan | |
| 10.28 | Slim kiest CV (dure stroom) of Verwarmen, kamer op 20° | CV naar 7°, "Warm genoeg"; bij 19,5° CV weer op 20 | |
| 10.29 | Wand: thermostaatscherm › € Prijzen | Paneel met stroom, gas, warmte airco / CV, COP, buiten en "Goedkoopst: …"; tik erop = dicht | |
| 10.30 | Slim, airco verwarmt, kamer > 1° te koud | CV springt pas bij als de kamer in 30 min < 0,3° warmer werd (of > 3° te koud) | |
| 10.31 | Airco verwarmt via Slim, 1 uur | sensor.noir_bespaard stijgt (schatting ± €0,30–0,50 per uur koude kamer); wand € Prijzen toont "Bespaard dit jaar"; Builder Airco › 2 toont het bedrag | |
| 10.32 | Builder: Airco-verbruik kiezen (W- of kWh-sensor) | Teller rekent met het echte verbruik; na HA-herstart blijft het bedrag staan | |
| 7.15 | Remote: muis of toetsenbord openen vanaf Bronnen of de IPTV-lijst, dan Terug (knop of toets) | Terug naar dat scherm, niet Home | |
| 7.16 | Remote: IPTV-lijst, 45 vasthouden = "Bedient tv", laten inslapen (Eco), wekken | Weer op de IPTV-lijst, D-pad bedient nog de tv (lijst gedimd) | |
| 10.33 | Slim: airco uit door "warm genoeg", kamer zakt naar 19,5 | Airco gaat vanzelf weer aan (log: "NOIR smart: airco ('heat', …)") | |
| 10.35 | Builder › Updates › **Vanzelf** + Opslaan; nieuwe testbuild uitbrengen | Binnen ~10 min eerst de app gedownload en HA herstart vanzelf; daarna wandpaneel en dock (speaker even gedempt), remote als hij wakker is (log: "installing … by itself", "restarting Home Assistant by itself") | |
| 10.36 | **Met de hand** (standaard) | Niets vanzelf; alleen stabiele versie van de app volgt met melding (zoals vroeger) | |
| 7.17 | TV-scherm/TiviBro: remote laten liggen tot het scherm zwart is (Full 60 s, Eco 20 s), dan 1× pijltje | TV beweegt meteen (niet eerst alleen het scherm aan); op Home blijft de eerste druk alleen wekken | |
| 8.41 | TiviBro open op de tv; remote: IPTV › Lijsten | Na Favorieten: Verder kijken, Mijn films, Mijn series (alleen als ze niet leeg zijn) | |
| 8.42 | Mijn films › film tikken | Film speelt op de tv vanaf waar je stopte | |
| 8.43 | Mijn series › serie tikken | De aflevering waar je was (anders de eerste niet-gekeken) speelt | |
| 7.18 | Muis / toetsenbord openen vanaf elk scherm (Bronnen, tv-scherm, IPTV-lijst, muziek…), dan de **fysieke** Terug-toets | Terug op het scherm waar je was (zelfde als Terug op het scherm) | |
| 8.44 | TiviBro › Lijsten › een lijst: **Terug** (knop op scherm én fysieke toets) | Lijst → Lijsten → favoriete tegels → pas daarna Bronnen; knop heet "Terug"; lang Terug = meteen Bronnen | |
| 8.45 | Mijn series › serie (met ›) tikken | Lijst: "▶ Verder kijken: S.. E..", dan Seizoen 1, 2… (met ›); seizoen tikken = afleveringen (✓ = gezien); aflevering tikken speelt hem; Terug gaat één niveau omhoog | |
| 8.46 | Serie › seizoenen › afleveringen | Geen vierkantjes: ▶ voor Verder kijken, › achter een map, ✓ voor gezien | |
