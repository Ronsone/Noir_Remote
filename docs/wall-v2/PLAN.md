# NOIR Wall v2 – plan (voorstel, nog niets gebouwd)

Status: **plan + mockups**. Geen firmware gebouwd, geen release, niets op `main`. Branch: `claude/noir-wall-v2-plan`.

Beelden in deze map:
- `compare.png` – nu (wall 0.2.10 in de simulator) naast v2 (mockup)
- `v2-home.png`, `v2-room.png`, `v2-media.png`, `v2-voice.png`, `v2-ambient.png` – de vijf v2-schermen op echte panelmaat (1024 × 600, 1:1)
- `mockups.html` – de bron van de mockups (HTML, alleen om te kijken; op het paneel wordt het LVGL)

---

## 1 · Eerst meten – wat is bewezen, wat nog niet

### Bewezen (broncode van ESPHome 2026.11.1 = de versie in `firmware.yml`, en deze repo)

| # | Wat | Waar te zien | Gevolg |
|---|---|---|---|
| B1 | LVGL heeft **één** tekenbuffer van 25 % (1024 × 150 regels ≈ 300 kB), *partial mode*, geen tweede buffer | `lvgl_esphome.cpp` `setup()`: `lv_display_set_buffers(…, draw_buf_, nullptr, …)`; `noir-core.yaml` `buffer_size: 25%` | Een vol scherm = 4× tekenen → kopiëren → wachten → tekenen. Tekenen en kopiëren lopen **na elkaar**, nooit tegelijk. |
| B2 | Kopiëren naar het scherm: `esp_lcd_panel_draw_bitmap` naar **één** framebuffer (`num_fbs = 1`), daarna wacht de CPU op een semaphore | `mipi_dsi.cpp` `write_to_display_()` | CPU staat stil tijdens elke kopie; geen vsync-wissel, dus scheuren (tearing) kan bij bewegen. |
| B3 | Tekenen op **één core**: `LV_DRAW_SW_DRAW_UNIT_CNT = 1` | `lvgl/__init__.py` r. 382 | De P4 heeft 2 cores; de tweede helpt nooit mee. |
| B4 | **Geen 2D-hardware** (PPA) bij tekenen: `LV_USE_PPA = 0` omdat ESPHome nog ESP-IDF **5.5.6** gebruikt (PPA in LVGL vraagt IDF 6) | `lvgl/__init__.py` r. 361–367, `esp32/__init__.py` r. 1242 | Alles in software. |
| B5 | LVGL draait **in de ESPHome-hoofdlus** (`lv_timer_handler()` in `loop()`), samen met API, microfoon naar HA, Wi-Fi via de C6 | `lvgl_esphome.cpp` r. 913–939 | Elke trage component in de lus = haperend beeld en trage touch. |
| B6 | Touch wordt **gepold** elke 20 ms (de interrupt-pin wordt alleen gebruikt om wakker te worden) + LVGL leest elke 16 ms | `crowpanel101.yaml` `update_interval: 20ms` | 20–36 ms vertraging vóór er iets getekend wordt. |
| B7 | Toestanden uit HA komen via **HTTP-polling**: elke 2–3 s een nieuwe TCP-verbinding (geen keep-alive), alleen zolang dat scherm open is; na een tik pas na 0,9–1,5 s | `noir-ui.h` `lights_http` (r. 2442 e.v., `next_at = now + 2000/3000`) | Iemand zet een lamp aan via de app → het paneel ziet het pas tot 3 s later. Dit voelt als "traag", ook als het tekenen snel is. |
| B8 | De wall-UI is het **remote-ontwerp (240 × 320) opgeschaald** met factor 1,51 | `noir-ui.h` `layout_init()` | Veel lege ruimte, knoppen "Terug/Thuis" onderaan, lijsten i.p.v. bediening (zie `now-lights.png`). Mooier wordt het pas met een eigen wall-ontwerp. |
| B9 | Geschaalde/gedraaide plaatjes zijn op de P4 uit (strepen) → achtergrond weg | `noir-ui.h` `img_transform_ok()` | Bevestigt: op het paneel alleen plaatjes op ware grootte. |

### Gemeten in de simulator (PC, LVGL 9.5; alleen de verhoudingen tellen)

Nieuwe optie `--bench` (en `--p4` = zonder opgerekte achtergrond, zoals op het paneel) in `simulator/src/main.cpp`:

```
./build/noir-simulator --size 1024x600 --bench --p4
  home   full 7.9 ms | lights 6.7 | audio 7.4 | tv 7.3 | airco 10.9 | music 8.6
```

Met callgrind uitgesplitst:
- **zonder** achtergrond: het echte LVGL-tekenwerk is ~**9 miljoen instructies per vol 1024 × 600 scherm**; de rest is SDL (alleen simulator).
- **met** opgerekte achtergrond (zoals de PC hem tekent): `transform_al88` = **63 %** van al het tekenwerk. Eén opgerekt plaatje kost meer dan het hele scherm. → Ontwerpregel voor v2: nooit schalen op het apparaat.
- Het airco-scherm (boog) is het zwaarst (+40 %).

### Schatting – **niet bewezen**, moet op het paneel gemeten worden

9 M instructies op een 360 MHz RISC-V met PSRAM ≈ 30–60 ms tekenen per vol scherm + ~5–10 ms kopiëren (1,2 MB) → **ongeveer 15–25 beelden/s** bij een schermwissel, minder als de hoofdlus druk is (spraak). Daarbovenop de 2–3 s van B7 voor data.

Wat ik op het paneel wil meten (mijlpaal M0, één testbuild, alleen meten):
1. tekentijd en kopieertijd per beeld (ms), beelden/s tijdens een swipe en een schermwissel;
2. touch → pixel: tijd van GT911-interrupt tot kopie klaar;
3. langste hoofdlus-ronde (ms) met en zonder spraak;
4. tik op lamp → bevestigde toestand uit HA (ms);
5. waar de tekenbuffer echt ligt (intern RAM of PSRAM – de code probeert eerst intern), vrij intern RAM / PSRAM;
6. hoe groot de firmware nu is t.o.v. het OTA-slot (~8,1 MB).
Alles als log én als diagnostische sensoren in HA ("Render fps", "Touch latency"). Zo beslissen we op cijfers, niet op gevoel.

---

## 2 · Architectuur – drie opties

| | **A. ESPHome + LVGL bijstellen** | **B. Eigen ESP-IDF-app + LVGL 9 + eigen HA-websocket** | **C. ESPHome als "OS", eigen tekenmotor** (advies) |
|---|---|---|---|
| Wat | Alleen YAML: grotere buffer, minder tekenen | Alles zelf: Wi-Fi (C6), HA-koppeling, spraak, wake word, OTA, Improv | ESPHome houdt Wi-Fi, API (HA voegt toe, versleuteld), spraak/Assist/wake word, OTA, Improv, speaker. Het **scherm** gaat naar een eigen component `noir_gfx` |
| Sneller | 1,5–2× (B1 deels) – B2, B3, B5, B6 blijven | 5–10× | 5–10× (B1–B3, B5, B6 opgelost; B7 via push) |
| Mooier | Nee – zelfde UI | Ja | Ja |
| Spraak/Assist | Blijft | Opnieuw bouwen (pipeline via websocket, microWakeWord zelf porten) | Blijft zoals het nu werkt |
| Sleutels | Blijft in HA | Paneel heeft een HA-token nodig → botst met "sleutels alleen in HA" | Blijft in HA (API-encryptie zoals nu) |
| Remote | Onveranderd | Splitst af | Onveranderd (blijft op ESPHome-LVGL) |
| Werk | Dagen | Maanden, hoog risico | Weken, risico klein door een spike vooraf (M1) |

**Advies: C.** Het snelle deel (tekenen) en het lastige deel (spraak, OTA, HA-koppeling) zijn los te knippen. ESPHome doet dat laatste al goed; alleen de schermketen is de rem.

### Hoe C eruitziet

```
                 core 0                                   core 1
  ┌─────────────────────────────────┐      ┌──────────────────────────────────────┐
  │ ESPHome-lus: API, Wi-Fi (C6),   │ queue│ noir_gfx-taak (hogere prioriteit)    │
  │ voice/Assist, OTA, media_player │ ───▶ │ LVGL 9, DIRECT mode                  │
  │ noir-app: config, acties,       │ ◀─── │ GT911 op interrupt (geen polling)    │
  │ toestanden (push uit HA)        │      │ 2 framebuffers in PSRAM, wissel op   │
  └─────────────────────────────────┘      │ vsync → geen kopie, geen scheuren    │
                                           │ 2e tekeneenheid (helpt op core 0)    │
                                           └──────────────────────────────────────┘
```

1. **Twee framebuffers + DIRECT mode** (`esp_lcd_new_panel_dpi` met `num_fbs = 2`): LVGL tekent direct in de buffer die niet zichtbaar is, het paneel wisselt op vsync. Geen 4× kopiëren meer, geen tearing. Alleen de gewijzigde stukken worden bijgewerkt.
2. **Eigen taak op core 1** met een vaste 16 ms-cadans: de ESPHome-lus (spraak!) kan het beeld niet meer laten haperen. Communicatie via een kleine wachtrij (`ui_post(...)`), geen gedeelde LVGL-aanroepen vanuit de lus.
3. **Touch op interrupt** in dezelfde taak: vinger → tekenen binnen één beeld.
4. **Push i.p.v. poll** (B7): de integratie volgt de entiteiten die op het paneel staan (`async_track_state_change_event`) en stuurt wijzigingen gebundeld (50 ms) via een nieuwe ESPHome-actie `noir_state` over de bestaande versleutelde API-verbinding. Doel: lamp in de HA-app aan → paneel < 300 ms. HTTP blijft voor configuratie, plaatjes en als terugval; de remote kan dezelfde push gebruiken als hij wakker is.
5. **"De server maakt het mooi"**: zware dingen (vervaagde albumhoes als achtergrond, kamerfoto's, verlopen, schaduwen) rekent de integratie in HA uit, op exacte pixelmaat, als RGB565 – zoals plaatjes nu al gaan. Het paneel plakt alleen dekkende plaatjes (de snelste weg). Past precies bij de P4-les "eerst voorrenderen".
6. **Lettertypes**: Inter als TTF met LVGL `tiny_ttf` + cache (de simulator doet dit al voor grote schermen) → elke maat mogelijk, geen glyph-lijsten in YAML.
7. **Later**: zodra ESPHome naar ESP-IDF 6 gaat, PPA (2D-hardware) aan voor vullen/mengen. Niet nodig om de 10× te halen.

Bestanden (voorstel): `firmware/components/noir_gfx/` (scherm + taak + touch), `firmware/wall/` (v2-UI: thema, onderdelen, schermen), `firmware/noir-wall.yaml` zonder `lvgl:`. De gedeelde logica (config, acties, modules) blijft in `firmware/core/`; de remote verandert niet.

---

## 3 · UI/UX – wat "10× mooier en praktischer" betekent

Zie `compare.png` en de vijf `v2-*.png`.

**Principes**
1. **Ontworpen voor 10″ op armlengte én van 3 m.** Links het kijkdeel (tijd, weer, straks), rechts het doe-deel. Geen opgeschaalde remote meer.
2. **Kamers eerst, dan apparaten.** Kamers komen uit de HA-gebieden (areas); in de NOIR Builder kun je volgorde en inhoud aanpassen. De bestaande tegels blijven bestaan (als onderdeel van een kamer of als pagina "Tegels").
3. **"Nu"-kaart**: één kaart die laat zien wat er gebeurt – muziek, TV aan, wasmachine klaar, deurbel. Wisselt vanzelf.
4. **Direct bedienen**: grote verticale lampschuiven (tik = aan/uit, schuiven = dimmen) i.p.v. "lang drukken = dimmen". Klimaat als boog met −/+.
5. **Navigatie**: vaste rail links (Thuis, kamers, media, meer). Geen Terug/Thuis-knoppen onderaan; swipe vanaf links = terug.
6. **Beweging**: 150–250 ms, ease-out, alleen kleine gebieden en dekkende lagen (schuiven, geen schermbrede vervaging). Doel 60 beelden/s waar iets beweegt.
7. **Typografie**: Inter; cijfers licht (300), titels 500; vaste schaal 14 / 17 / 20 / 26 / 34 / 46 / 118 px; labels in kapitalen met letterspatie.
8. **Kleur**: diep zwart, drie oppervlakniveaus, **amber = licht aan**, blauw = spraak/koel, jouw accentkleur uit de Builder. Toestand zie je aan kleur en vulling, niet aan de woorden "Aan/Uit".
9. **Rust 's nachts**: na 2 min een gedimde klok + volgende afspraak + slapende Spat (inbrandvrij: elke minuut een paar pixels verschuiven). Aanraken = Thuis.
10. **Prestatiebudget is een ontwerpregel**: dekkende kaarten, max. één verloop per kaart (voorgerenderd), geen live vervaging/schaduw op het paneel.

**Spat** krijgt een vaste rol: klein linksonder als microfoonknop ("Zeg Okay Nabu of tik op Spat"), groot in een gesprek met de tekst als chat-bubbels en knoppen voor het antwoord ("Ja, om 8 uur"), slapend in de nachtstand, en hij reageert op gebeurtenissen (deurbel: kijkt naar de deur). De voorgerenderde Spat-frames van nu blijven bruikbaar.

### Drie ontwerprichtingen (los van NOIR) – `directions.png`

Je gaf vrije hand in het uiterlijk. Daarom drie echt verschillende richtingen, met wat ze kosten op de P4:

| | **A · Aurora** (advies) | **B · Papier** | **C · Speels** |
|---|---|---|---|
| Gevoel | Sfeervolle kleurlucht die **de dag volgt** (ochtend perzik, middag blauw, avond paars, nacht inkt), "glazen" kaarten | Warm, licht, rustig, als een mooi tijdschrift; schreefletter voor klok en datum | Spat's wereld: felle kleurblokken, dikke vormen, Spat groot en pratend |
| Past bij | Woonkamer, avond | Keuken/hal overdag | Gezin, kinderen |
| Snel op de P4? | **Ja, met een truc**: echte vervaging kan het paneel niet live. HA rekent de lucht én een vervaagde versie uit; de "glazen" kaart is gewoon het uitsnijdsel van die vervaagde versie → **één dekkend plaatje**, geen mengwerk | Ja: effen vlakken, nauwelijks mengen | Ja: effen vlakken; emoji worden kleine plaatjes (LVGL kan geen kleur-emoji) |
| Nacht | Lucht wordt inkt, gedimde klok | Schakelt 's avonds automatisch naar donker | Spat gaat slapen, kleuren dimmen |

Advies: **A · Aurora** als basis, met **B** als lichte daglook (automatisch wisselen op tijd of zon) en de **speelsheid van C in Spat** (groot en pratend in gesprekken). De thema's zijn alleen kleuren, lettertypes en achtergronden: de schermen eronder zijn hetzelfde, dus kiezen kost geen dubbel werk. In de NOIR Builder kies je het thema (zoals de skins nu).

Beelden: `dir-aurora-home.png`, `dir-aurora-room.png`, `dir-paper-home.png`, `dir-playful-home.png`. Bron: `directions.html`. Lettertypes (Manrope, Fraunces, Baloo 2) zijn vrij (OFL), net als Inter.

**Schermen in de mockups (donkere variant)**
- `v2-home.png` – Thuis: klok/weer/straks, kamers, Nu-kaart, sferen.
- `v2-room.png` – Kamer: rail, lampschuiven, klimaat, muziek van die kamer, sferen van die kamer.
- `v2-media.png` – Muziek: grote hoes, achtergrond uit HA, wachtrij/bibliotheek/radio (Music Assistant zoals nu).
- `v2-voice.png` – Gesprek met Spat.
- `v2-ambient.png` – Nacht.

---

## 4 · Stappenplan (elke stap eindigt in iets wat je ziet of test)

Regel: wijzigingen verzamelen, **één testbuild per mijlpaal**, alleen na jouw "ok / testbuild maken".

| | Mijlpaal | Je ziet / test | Build? |
|---|---|---|---|
| **M0** | **Meten**: meetpunten in de huidige wall (zie §1), niets aan de UI | Tabel met echte cijfers van jouw paneel; sensoren in HA | 1 testbuild |
| **M1** | **Spike `noir_gfx`**: twee framebuffers, eigen taak, touch op interrupt; toont een testscherm + een bestaand scherm | Voor/na-cijfers (fps, touch-latency) en een filmpje. **Ga/stop-moment voor optie C** | 1 testbuild |
| **M2** | **Push-toestanden**: `noir_state` in integratie + firmware (ook bruikbaar voor de remote) | Lamp in HA-app aan → paneel < 300 ms | HACS-update + 1 testbuild (mag samen met M1) |
| **M3** | **Ontwerpsysteem in de simulator**: thema, kaart, schuif, chip, rail, Nu-kaart op 1024 × 600 | Simulator-screenshots naast de mockups | Geen |
| **M4** | **Thuis + Kamers** + Builder-sectie "Kamers" (uit HA-gebieden) | Echt bedienen op het paneel | 1 testbuild |
| **M5** | **Muziek** + achtergronden uit HA (voorgerenderd) | Nu-kaart en mediascherm met hoes | 1 testbuild |
| **M6** | **Spat + nachtstand** in de nieuwe UI | Gesprek en nacht op het paneel | 1 testbuild |
| **M7** | **Afronden + overstap**: oude wall-configuratie werkt nog (tegels als pagina), release na jouw ok | Release-kandidaat | Release na ok |

**Wat compatibel blijft**
- **Remote (Rev6)**: verandert niet – blijft op `noir-core.yaml` + ESPHome-LVGL. Hij profiteert later alleen van push (M2).
- **Integratie / NOIR Builder**: alles komt erbij, niets verdwijnt. De config krijgt een extra deel voor de wall; bestaande tegels, TV-bronnen, audio, muziek, scènes blijven werken.
- **Spraak**: zelfde ESPHome `voice_assistant`, Assist-pipeline, Google STT/TTS, Claude als gespreksagent.
- **Updates**: zelfde OTA-kanaal (stabiel/test); terug naar 0.2.x kan altijd via OTA. Firmwaregrootte bewaken t.o.v. het 8,1 MB-slot (M0 meet het).

---

## 5 · Wat ik van je wil weten

1. **Architectuur**: C (advies), A of B?
2. **Uiterlijk**: A · Aurora (advies, met Papier als daglook), B · Papier, C · Speels, of de donkere variant?
3. **Indeling**: kamers eerst zoals in de mockups, of de huidige tegels houden maar in de nieuwe stijl?
4. **M0**: mag ik de meet-testbuild maken (alleen meten, niets aan de UI)?
