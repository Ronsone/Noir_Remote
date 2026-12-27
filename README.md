<p align="center"><img src="docs/hero.png" width="100%" alt="NOIR – a calm, dark remote for Home Assistant"></p>

<p align="center">
  <b>NOIR turns the OpenRemote Rev6 into a calm, dark remote for your home.</b><br>
  Big tiles, few words, one tap. You set it up in Home Assistant – no code, no YAML editing.
</p>

<p align="center">
  <a href="https://ronsone.github.io/Noir_Remote/demo.html"><b>Try the demo</b></a> ·
  <a href="#setup--about-15-minutes"><b>Get started</b></a> ·
  <a href="#the-noir-builder">NOIR Builder</a> ·
  <a href="docs/tv.md">TV</a> ·
  <a href="#inside">How it works</a> ·
  <a href="#help-translate">Translate</a>
</p>

<br>

| ✦ **Simple** | ✦ **Yours** | ✦ **Open** |
|---|---|---|
| One screen per task. Text only where it helps. Nederlands, English, Deutsch, Français or Español. | Build your screens in the **NOIR Builder** – what you see is what the remote shows. | Any TV, speaker, light or airco in Home Assistant. One firmware for everyone, free, MIT licensed, every feature a small module. |

<p align="center"><img src="docs/screens.png" width="100%" alt="Home, TV, Audio, Airco, Lights"></p>

## What it does (remote 0.7 · wall panel 0.2 · dock 0.1)

| | |
|---|---|
| **Home** | Big tiles. You choose what each one opens. |
| **TV** | Any TV in Home Assistant. Your inputs and apps as tiles with their logo – or your own picture. Pick one and the TV screen goes one level deeper: big logo, the TV's status, on/off, mouse and up to 4 buttons of that source (e.g. *PS5 on/off*); the D-pad then drives the TV, hold Back for the sources again. Opened while the TV plays a known source, it goes straight there. Keys by infrared. **Mouse** (LG webOS): a touchpad screen moves the TV's cursor – drag, tap to click, a strip to scroll (like a phone); open it with the mouse button on the TV screen, a *TV mouse* tile or key 45. **Keyboard** (LG webOS): type in the TV's search boxes with a letter wheel – swipe it or use up/down (hold = faster), OK types, left deletes, right is a space. |
| **Lights** | Tap = on/off, hold = dim. |
| **Scenes** | Your scenes and scripts, plus *All off*. |
| **Audio** | Your speaker: on/off, its sources, volume, subwoofer and what is playing. Play/pause and next with the remote's keys. |
| **Airco** | One or more aircos (rooms): a dial around the temperature, modes, fan and swing. Any airco in Home Assistant, or the remote's own infrared (Mitsubishi Heavy). |
| **Thermostat** | Your heating (any climate entity, e.g. a generic thermostat on a boiler): a dial with the set and the room temperature – a flame while it heats, snow while it cools. **Slide the knob over the ring** to set it (touch), or tap – and + (half a degree per tap). |
| **Music** | Music Assistant: now playing with cover, your playlists, albums and radio, search, a chip per room. |
| **Voice** | "Okay Nabu" on the wall panel, with **Spat** – a small animated character on the screen. NOIR adds its own sentences to Home Assistant Assist: **"speel <artist / playlist / song>"** plays it from Music Assistant and keeps playing ("play …" in English), **"zet de tv op PS5"** switches the TV to that input (also "…playstation vijf"), turning the TV on first. Turn on *Prefer handling commands locally* when your Assist agent is an AI. |
| **Vacuum** | Any robot vacuum in Home Assistant: status and battery, start/pause, back to the dock, locate. Optional settings you tap through on the remote – cleaning mode (vacuum, mop or both), suction, mop water – and up to 8 room tiles (room number for Dreame, Xiaomi, Roborock; a script for any other brand). |
| **Keys** | **Home (41)**: on the TV screen once = the TV's Home menu, twice = NOIR Home; elsewhere NOIR Home. **Key 45**: once = the TV mouse, twice = switch between mouse and keyboard. Volume and mute reach your speaker or TV on every screen. |
| **D-pad** | The screen you see decides: on the TV screen the arrows go to the TV, on the Airco screen they set temperature and mode, everywhere else a focus ring moves over the buttons and sliders – OK presses, hold OK = long press, left/right moves a slider. |
| **Your look** | In the NOIR Builder (*Look*): your own accent colour, your own background, and a picture per tile and per TV source. Upload your own. For a matching set the Builder writes a prompt for any chatbot that makes pictures (ChatGPT, Gemini, Copilot, …): your style plus every tile with the shape it has on your screen. The remote fetches the pictures at its own size. |
| **Settings** | On the remote: **Full** (always ready) or **Eco** (longer battery), four skins, Wi-Fi, a button test. |
| **Battery** | Never runs flat: below 5 % it says *Battery almost empty – charge me* and sleeps (Wi-Fi and screen off). The power key wakes it; it also looks every 15 minutes and starts by itself once it is charging or has enough again. Put it in the **dock** (or plug in the charger) and a **charging screen** shows within a second – read from the charger chip itself: the clock, the battery % and a ring that **pulses while it charges** and stands still at *Full*. A flat remote that sleeps wakes up as soon as it goes in the dock. A tap or key closes it. In Home Assistant: battery %, voltage, charge rate, *Charging*, and *Test battery sleep*. |

What comes next – updating locally through Home Assistant, more remotes, Italian, heating – is in the [roadmap](docs/roadmap.md). Which tiles your home screen shows is up to you: add and remove them in the NOIR Builder.

**Try it first:** the **[demo](https://ronsone.github.io/Noir_Remote/demo.html)** shows the remote's screens in your browser, with sample data – tap the tiles or use the D-pad under the screen (or the arrow keys and Enter on your keyboard).

## Setup – about 15 minutes

**You need:** an OpenRemote Rev6 with a USB-C cable that carries data (not a charge-only cable) · Home Assistant with [HACS](https://hacs.xyz) · a PC or Mac with Chrome or Edge.
No programming, no files, no keys to copy.
NOIR runs on the **OpenRemote Rev6** (ESP32-S3). Older OMOTE / OpenRemote boards (Rev4 and earlier, the original ESP32 without PSRAM) are not supported.

**Wall panel (new, test):** the same NOIR on an **Elecrow CrowPanel Advanced 10.1"** (ESP32-P4, 1024 × 600 touch) – install it with the second button of the [installer](https://ronsone.github.io/Noir_Remote/); it is set up via `noir-wall setup` and gets its own home screen in the NOIR Builder. Board file: `firmware/boards/crowpanel101.yaml` (V1.1 and newer).

**Dock (new, test):** the **OpenRemote Rev6 dock** (ESP32-C3 with four IR LEDs and a CC1101 433 MHz radio) as a NOIR device: always on, always on Wi-Fi, it sends infrared and 433 MHz signals for Home Assistant – and learns 433 MHz remotes (gate, garage, sockets). Flash it once over USB (`firmware/dock/beta/firmware.factory.bin` with [ESPHome Web](https://web.esphome.io)), join `noir-dock setup`, add it in Home Assistant. The remote and the wall panel send their TV keys **straight to the dock over ESP-NOW** (a few milliseconds, also while Home Assistant restarts – Home Assistant takes over when the dock does not answer); voice turns the TV on through the dock too. In the NOIR Builder (*TV*) choose **Infrared via**: remote only or dock only (never both at once: two senders garble the signal at the TV). Firmware: `firmware/noir-dock.yaml`.

### 1 · Home Assistant
1. Click this button – it opens HACS in your own Home Assistant with NOIR Remote filled in:

   [![Open NOIR Remote in HACS](https://my.home-assistant.io/badges/hacs_repository.svg)](https://my.home-assistant.io/redirect/hacs_repository/?owner=ronsone&repository=Noir_Remote&category=integration)

   Press **Download** (bottom right) → **Download**. Then restart Home Assistant: *Settings → System → ⏻ Restart*.
2. Click this button and press **Submit**:

   [![Add NOIR Remote](https://my.home-assistant.io/badges/config_flow_start.svg)](https://my.home-assistant.io/redirect/config_flow_start/?domain=noir_remote)

   *(Or: Settings → Devices & services → Add integration → NOIR Remote.)*

<details><summary>Without HACS</summary>

Install the **Samba share** add-on. The config folder of Home Assistant then opens on your PC (Windows Explorer: `\\homeassistant.local\config`).
Download this page (**Code → Download ZIP**), unzip it and drag the folder `custom_components/noir_remote` into `config/custom_components`. Restart Home Assistant.
</details>

### 2 · Firmware – from your browser
1. Connect the remote to your PC with the USB-C cable.
2. Open the **[NOIR installer](https://ronsone.github.io/Noir_Remote/)** in Chrome or Edge, press **Installeren** and choose the remote's port.
   It takes about two minutes.

### 3 · Wi-Fi
The remote starts its own Wi-Fi network. Connect your phone to **noir-remote setup**, a page opens: choose your Wi-Fi and fill in the password (2.4 GHz Wi-Fi).

### 4 · Done
Within a minute Home Assistant adds the remote by itself – the encryption key, the actions and the connection to NOIR Remote are all set up for you.
You find it under *Settings → Devices & services → ESPHome*.

### 5 · Your screens
Open **NOIR Builder** in the sidebar and make the remote yours – see below.

## The NOIR Builder

The NOIR Builder is the page in Home Assistant's sidebar where you build your remote. No code, no files: you pick things from lists.

- **Left: the preview.** What you see is what the remote shows.
- **Top: one tab per screen.** Change something and press **Save** – the remote picks it up within seconds (it gets a nudge from Home Assistant; otherwise within 15 minutes).
- Everything is in Nederlands, English, Deutsch, Français or Español – switch under *Remote → Language*; the remote follows. Your language missing? See [Help translate](#help-translate).

<p align="center"><img src="docs/builder/home.png" width="100%" alt="NOIR Builder – the Home tab: the tiles of your home screen, with the preview on the left"></p>

| Tab | What you do there |
|---|---|
| **Home** | The tiles on your home screen. **Add tile**, choose what it **opens** (TV, Audio, Lights, Scenes, Airco, **Music** – the Music Assistant screen: cover, title, progress, play/pause, previous/next, shuffle, repeat, volume, a chip per room, and your playlists (favourites first), radio and albums as tiles: tap = play in that room; **Search** finds songs, albums and artists in Music Assistant (also outside your library) – tap the box and type (wall panel: a full keyboard; remote: the letter wheel), Enter = search. On the remote the list has its own page: the bottom button **Lists** opens it, Back returns to Now playing –, All off, settings – or switch one device, or run a scene/script), give it a name and icon, and a size: **Half**, **Full**, **Large** or **Extra large** (3 columns – e.g. a week calendar on a wall panel). Or make it an **info tile**: **Weather** (temperature, the next hours and days), **Calendar** (your next events; Large / Extra large: a card per day – tap it for the full calendar: week or month, page with < >, tap a day for its events) or **Value** (a stock, crypto or any sensor, live, with its change – the day change the sensor reports itself, such as Yahoo Finance, else the last 24 hours – and a small line). For a wall panel there are three more: **Clock** (the time big, the date and the weather), **Values in one tile** (up to 6 prices or sensors, e.g. BTC, ETH, AEX, S&P 500, each with its change and a trend line), **Now playing** (Spotify or any media player, with previous / play-pause / next) and **Lamps on Home** (your lamps with their state, tap = on/off, hold = dim). Reorder or remove them with the arrows and ×. |
| **Lights** | Add your lamps. Tap = on/off, hold = dim (for dimmable lights). |
| **Scenes** | Your scenes and scripts as tiles. *All off* is always there. |
| **TV** | 1 your TV · 2 its brand for infrared – press **Test · On** to check · 3 your speaker (optional, with *Switch it on with: source* for speakers that wake up that way) · 4 tap the inputs and apps you want; logos are picked for you. Your TV must be on to see its inputs. More in [docs/tv.md](docs/tv.md). |
| **Audio** | 1 your speaker · 2 tap its sources (up to 6), rename them · 3 *Now playing* from another player (optional, e.g. Music Assistant) · 4 a subwoofer level (optional). |
| **Airco** | Per room: a name and how it is controlled – a **climate entity** in Home Assistant (any brand) or the remote's **own infrared** (Mitsubishi Heavy). Up to 4 rooms; on the remote you switch between them. |
| **Vacuum** | 1 your robot vacuum · 2 optional settings to tap through on the remote (select entities: cleaning mode, suction, mop water – picked for you when the vacuum has them) · 3 rooms: a room number (Dreame, Xiaomi, Roborock; the vacuum's own rooms show as chips) or a script for any other brand. |
| **Look** | Accent colour, background and a picture per tile (upload). **Copy prompt** gives you a text for any chatbot that makes pictures – it lists every tile with its shape on the chosen device, your TV sources and the background. TV sources get their own picture on the **TV** tab. |
| **Remote** | Mode (**Full** / **Eco**), language, **Updates** (one **Update** button for the remote and NOIR Remote itself, channel **Stable** or **Test**) and *First-time setup* with a link to the installer. |

A screen only works once it has a tile on **Home** – e.g. add a tile *Audio screen* after setting up Audio.

**Info tiles and the internet.** The remote only talks to Home Assistant; the data comes from the integrations you already have there. *Weather* needs a weather integration (Met.no and most others fetch from the internet – a local weather station works without). *Calendar* works fully offline with Home Assistant's **Local Calendar**; Google or CalDAV calendars need the internet. *Value* shows any number sensor – crypto and stock prices come from online integrations, energy or temperature sensors are local. The 24-hour change and the line come from Home Assistant's history (recorder). *Music* needs the **Music Assistant** integration in Home Assistant; its players appear as rooms.

**Screen (wall panel).** In Home Assistant the switch *Screen* turns the panel's screen off until you touch it; **All off** on any NOIR device does the same. At night (23:00–07:00) the screen goes off by itself 2 minutes after the last touch.

**Speaker (wall panel).** The panel appears in Home Assistant as a media player (*Speaker*): announcements, text-to-speech and sounds play on its speakers.

**More NOIR devices** (e.g. a wall panel next to your remote): each one shows up at the top of the Builder by itself, with its board and screen size. Pick one and give it its own home screen – a device starts with the tiles of your first remote and gets its own list as soon as you change something. Tiles come in four sizes (**Half**, **Full**, **Large**, **Extra large**); the preview shows the device's real grid. What a device can't do is hidden for it: infrared (TV keys, airco by IR), the battery modes. Lights, scenes, TV, audio and airco are shared by all devices. **Update** updates every NOIR device one after the other, then NOIR Remote itself. And when a remote gets a new release another way (Home Assistant's own update, for example), NOIR Remote downloads the same version of itself and asks for a restart.

<details><summary><b>Screenshots of every tab</b></summary>

| | |
|---|---|
| **TV** – your TV, brand for infrared, speaker, sources with logos<br><img src="docs/builder/tv.png" alt="TV tab"> | **Audio** – speaker, sources, now playing, subwoofer<br><img src="docs/builder/audio.png" alt="Audio tab"> |
| **Airco** – rooms, each via Home Assistant or infrared<br><img src="docs/builder/airco.png" alt="Airco tab"> | **Remote** – mode, language, firmware updates<br><img src="docs/builder/remote.png" alt="Remote tab"> |
| **Lights** – your lamps, dimmable or on/off<br><img src="docs/builder/lights.png" alt="Lights tab"> | **Scenes** – scenes and scripts as tiles<br><img src="docs/builder/scenes.png" alt="Scenes tab"> |

</details>

## Updating

Your screens and settings stay.

*NOIR Builder → Remote → Updates* → **Update**. One button for everything – it checks first and only does what is needed:
- **the remote** downloads its new firmware itself and restarts;
- **NOIR Remote in Home Assistant** (the Builder and the link to your remotes) is updated through HACS, then Home Assistant restarts and the Builder reloads by itself. No new version = no restart.

Every NOIR device has its own firmware and version (the remote 0.7.x, the wall panel 0.1.x): a change for the remote does not touch the wall panel, and the other way round. The app (NOIR Builder) is one, for all devices.

**Stable** (default) gets released versions only. **Test** gets the newest build first – for testers; its version ends in *beta* (e.g. `0.7.4-beta.31`), so you always see you are on a test build. Switch back to Stable any time. To test new Builder features too, a test build can come with a pre-release of the app: in HACS open NOIR Remote → ⋮ → *Redownload*, turn on *show beta versions* and pick it.
(You can still update the usual way too: *Settings → Updates* in Home Assistant.)

**Coming from version 0.2** (with a `secrets.yaml`)? Install the new firmware once with the [installer](https://ronsone.github.io/Noir_Remote/) via USB and set up Wi-Fi (steps 2 and 3).
In Home Assistant, delete the old *noir-remote* under ESPHome first; the new one is added by itself.

<details><summary>Build the firmware yourself (developers)</summary>

With Python 3: `pip install esphome`, then in the folder `firmware`: `esphome run noir-remote.yaml`.
GitHub checks that the firmware builds on every change in `firmware/` (`.github/workflows/firmware.yml`). **Run workflow** publishes the newest build to the **test** channel. The **stable** channel only changes when you **release**:
raise `substitutions: version` in `noir-remote.yaml`, then *GitHub → Actions → Firmware → Run workflow*, tick **Make it stable** → **Run workflow** (it makes the release `v` + that version itself). Or by hand: *Releases → Draft a new release*, tag `v0.7.5` → **Publish**.
Only then do the installer and the remotes on Stable get it. Tick **pre-release** instead for a test build with a pre-release of the app (HACS beta); stable stays as it is.
</details>

## Inside

```
firmware/
  noir-remote.yaml    the remote = core + boards/rev6.yaml (name, version, update channel)
  noir-wall.yaml      the wall panel = core + boards/crowpanel101.yaml + core/voice.yaml (Okay Nabu, Spat)
  noir-dock.yaml      the dock: infrared + 433 MHz for Home Assistant (no screen, no core)
  core/               the same on every NOIR device – the core knows no boards, only capabilities
    noir-core.yaml    Home Assistant link, updates, Wi-Fi setup, fonts, LVGL
    noir-ui.h         the screens (shared with the simulator)
    mdi_icons.h       the icons NOIR Builder offers (tools/check_icons.py keeps the font in sync)
    noir-app.h        starts the modules
    modules/          one file per feature: core, home, lights, scenes, tv, audio, music, airco, thermostat, calendar, mouse (+ keyboard), vacuum, pictures, info, power, nav
  boards/rev6.yaml    OpenRemote Rev6 hardware: display, touch, keys, infrared, battery + its capabilities
  boards/crowpanel101.yaml  Elecrow CrowPanel Advanced 10.1" (ESP32-P4): the wall panel (noir-wall.yaml)
  components/         Rev6 drivers (from ESPHomeRemote by Aggro600)
  logos/              logos for TV sources (made by tools/make_logos.py)
custom_components/noir_remote/
  NOIR Builder panel, config + state endpoints for the remote
  link.py             links the remote by itself (confirm, actions, host + key)
  follow.py           the app follows the release the remotes run
  images.py           your pictures (tiles, background), served at each device's size
  music.py            Music Assistant for the Music screen
  voice.py            the Assist sentences: "speel …" (Music Assistant) and "zet de tv op …"
  frontend/           the NOIR Builder (one file, noir-builder.js)
  profiles.json       infrared codes per TV brand
  languages/          language packs (de, fr, es) – texts of NOIR Builder and the remote
  logos.json          which source name gets which logo
site/                 the installer page and the demo (GitHub Pages)
simulator/            all screens on your PC (SDL2 + LVGL), same screen code as the firmware
tools/                check_icons.py, check_languages.py, make_sim_font.py, make_logos.py, make_brand.py
```

**New feature = new module.** Copy `firmware/core/modules/scenes.h`, give it a name, handle its actions/keys, add it in `noir-app.h`.

## Help translate

NOIR speaks Nederlands, English, Deutsch, Français and Español. Want it in **your** language, or found a better word? You don't need to code:

1. Open **[languages/en.json](custom_components/noir_remote/languages/en.json)** – every text of NOIR Builder and the remote in one file.
2. Translate the values (not the keys) and keep the remote's texts short.
3. Send it in with the **[translation form](https://github.com/ronsone/Noir_Remote/issues/new?template=translation.yml)** – paste or attach your file. Or open a pull request.

A new language needs no new firmware: it comes with the next update of the integration. Details in [docs/languages.md](docs/languages.md).

## Credits

Hardware: [OpenRemote Rev6](https://github.com/LORDSn1per/OpenRemote-Hardware). Display, touch, key and battery drivers come from [ESPHomeRemote by Aggro600](https://github.com/Aggro600/ESPHomeRemote). Font: Inter (OFL). Icons: Material Design Icons, Lucide (ISC). Source logos: [Simple Icons](https://simpleicons.org) (CC0) – trademarks belong to their owners and only show which source a tile opens.

License: MIT
