// NOIR Builder - sidebar panel of the NOIR Remote integration.
// One tab per screen, live preview on the left, simple rows on the right. Save = the remote updates in seconds.

const TABS = [["home", "Home", "mdi:home-outline"], ["lights", "Lights", "mdi:lightbulb-outline"],
  ["scenes", "Scenes", "mdi:layers-outline"], ["tv", "TV", "mdi:television"], ["audio", "Audio", "mdi:speaker"], ["airco", "Airco", "mdi:snowflake"], ["vacuum", "Vacuum", "mdi:robot-vacuum"], ["look", "Look", "mdi:palette-outline"], ["remote", "Remote", "mdi:remote"]];
const OPENS = [["tv", "TV screen"], ["lights", "Lights screen"], ["scenes", "Scenes screen"], ["alloff", "All off"],
  ["tv_power", "TV on/off"], ["settings", "Remote settings"], ["toggle", "Toggle an entity"], ["run", "Run a scene or script"],
  ["audio", "Audio screen"], ["music", "Music screen (Music Assistant)"], ["airco", "Airco screen"], ["vacuum", "Vacuum screen"],
  ["weather", "Weather"], ["calendar", "Calendar (tap = week / month)"], ["value", "Value (stock, crypto, sensor)"], ["mouse", "TV mouse"],
  ["clock", "Clock (time, date, weather)"], ["ticker", "Values in one tile (prices)"], ["media", "Now playing (Spotify, …)"],
  ["lamps", "Lamps on Home (tap = on/off · hold = dim)"], ["thermostat", "Thermostat (heating / cooling)"]];
const INFO = { weather: ["weather"], calendar: ["calendar"], value: ["sensor", "input_number", "number"],   // info tiles: which entities
  clock: ["weather"], media: ["media_player"], thermostat: ["climate"], ticker: ["sensor", "input_number", "number"] };
const SHOWS = ["weather", "calendar", "value", "clock", "ticker", "media", "lamps", "thermostat"];   // tiles that show information (no picture, no action)
const OPENS_ICON = { tv: "noir:tv", lights: "noir:licht", scenes: "noir:scenes", alloff: "mdi:power", tv_power: "mdi:power",
  settings: "mdi:cog", toggle: "mdi:lightbulb", run: "mdi:play", audio: "noir:audio", airco: "mdi:air-conditioner",
  weather: "mdi:weather-partly-cloudy", calendar: "mdi:calendar", value: "mdi:chart-line", mouse: "mdi:mouse", vacuum: "mdi:robot-vacuum", music: "mdi:music",
  clock: "mdi:clock-outline", ticker: "mdi:chart-line", media: "mdi:music", lamps: "mdi:lightbulb-group", thermostat: "mdi:thermostat" };
const OPENS_LABEL = { tv: "TV", lights: "Lights", scenes: "Scenes", alloff: "All off", tv_power: "TV", settings: "Settings",
  audio: "Audio", airco: "Airco", weather: "Weather", calendar: "Calendar", mouse: "TV mouse", vacuum: "Vacuum", music: "Music", clock: "Clock", ticker: "Prices", media: "Now playing", lamps: "Lights", thermostat: "Thermostat" };
const ICONS = ["noir:tv", "noir:audio", "noir:licht", "noir:scenes", "mdi:power", "mdi:lightbulb", "mdi:floor-lamp", "mdi:ceiling-light",
  "mdi:lamp", "mdi:led-strip", "mdi:string-lights", "mdi:sofa", "mdi:bed", "mdi:movie-open", "mdi:music", "mdi:television",
  "mdi:sony-playstation", "mdi:nintendo-switch", "mdi:netflix", "mdi:youtube", "mdi:play", "mdi:weather-night", "mdi:white-balance-sunny",
  "mdi:silverware-fork-knife", "mdi:coffee", "mdi:fan", "mdi:air-conditioner", "mdi:thermometer", "mdi:blinds", "mdi:window-shutter",
  "mdi:door", "mdi:lock", "mdi:robot-vacuum", "mdi:home", "mdi:cog", "mdi:heart", "mdi:star", "mdi:leaf", "mdi:flash", "mdi:speaker"];
const INSTALL_URL = "https://ronsone.github.io/Noir_Remote/";
const LOGO_URL = (k) => `/noir_remote_static/logos/${k}.png`;
const NL = {"Home": "Home", "Lights": "Verlichting", "Scenes": "Scènes", "TV": "TV", "Remote": "Remote", "TV screen": "TV", "Lights screen": "Verlichting", "Scenes screen": "Scènes", "All off": "Alles uit", "TV on/off": "TV aan/uit", "Remote settings": "Instellingen remote", "Toggle an entity": "Iets aan/uit zetten", "Run a scene or script": "Scène of script starten", "Tiles on your home screen": "Tegels op je startscherm", "Add tile": "Tegel toevoegen", "Add light": "Lamp toevoegen", "Add scene": "Scène toevoegen", "Name": "Naam", "Opens": "Opent", "Entity": "Entiteit", "Size": "Maat", "Half": "Half", "Quarter": "Kwart", "Full": "Vol", "Dimmable": "Dimbaar", "On/off": "Aan/uit", "Scene or script": "Scène of script", "Also used by": "Ook gebruikt door", "Mode": "Modus", "Language": "Taal", "Always ready": "Altijd klaar", "Longer battery": "Langer op de accu", "First-time setup": "Eerste keer instellen", "Save": "Opslaan", "Unsaved changes": "Niet opgeslagen", "Saved – the remote updates in a few seconds.": "Opgeslagen – de remote past zich zo aan.", "What you see left is what your remote shows.": "Links zie je wat je remote laat zien.", "Tap a tile to edit it": "Tik op een tegel om hem aan te passen", "Tap = on/off · hold = dim": "Tikken = aan/uit · vasthouden = dimmen", "New tile": "Nieuwe tegel", "Up": "Omhoog", "Down": "Omlaag", "Drag": "Slepen", "Tap a tile to edit it – drag it onto another to swap them": "Tik op een tegel om hem aan te passen – sleep hem op een andere om ze te ruilen", "Remove": "Verwijderen", "Icon": "Icoon", "Settings": "Instellingen", "Loading…": "Laden…", "Your TV in Home Assistant": "Je tv in Home Assistant", "Switching on and keys": "Aanzetten en toetsen", "No infrared": "Geen infrarood", "Everything via Home Assistant": "Alles via Home Assistant", "Test": "Testen", "On": "Aan", "Off": "Uit", "Sent – did your TV react?": "Verstuurd – reageerde je tv?", "Brand not listed? See docs/tv.md – one small file adds it.": "Merk staat er niet bij? Zie docs/tv.md – één klein bestand voegt het toe.", "Speaker (optional)": "Speaker (optioneel)", "Switches on with the TV, gets the volume keys.": "Gaat aan met de tv en krijgt de volumetoetsen.", "Sources on your remote": "Bronnen op je remote", "Tap one below to add it. Up to 8.": "Tik hieronder op een bron om hem toe te voegen. Maximaal 8.", "Choose your TV first – its inputs and apps appear here.": "Kies eerst je tv – zijn ingangen en apps verschijnen hier.", "Add by hand": "Zelf toevoegen", "Logo": "Logo", "No logo": "Geen logo", "Brands": "Merken", "General": "Algemeen", "Source": "Bron", "No sources yet": "Nog geen bronnen", "— none —": "— geen —", "Install the firmware from your browser (Chrome or Edge): connect the remote by USB and press Install.": "Installeer de firmware vanuit je browser (Chrome of Edge): sluit de remote aan via USB en druk op Installeren.", "Open the installer": "Open de installer", "Connect your phone to the Wi-Fi network “noir-remote setup” and choose your own Wi-Fi.": "Verbind je telefoon met het wifi-netwerk “noir-remote setup” en kies je eigen wifi.", "Done: Home Assistant adds the remote by itself – no keys, no files.": "Klaar: Home Assistant voegt de remote vanzelf toe – geen sleutels, geen bestanden.", "No update found on your remote yet. Remotes with firmware 0.2 install the new firmware once via the installer (USB); after that, updates come here with one button.": "Nog geen update gevonden op je remote. Een remote met firmware 0.2 installeert de nieuwe firmware één keer via de installer (USB); daarna komen updates hier, met één knop.", "Updating…": "Bijwerken…", "keep the remote close to your Wi-Fi.": "houd de remote in de buurt van je wifi.", "New firmware": "Nieuwe firmware", "now": "nu", "Up to date": "Up-to-date", "Started – the remote restarts when it is done.": "Gestart – de remote herstart als hij klaar is.", "Stable": "Stabiel", "Test channel": "Test", "Released versions": "Vrijgegeven versies", "Newest build – for testers": "Nieuwste versie – voor testers", "Airco screen": "Airco-scherm", "— choose —": "— kies —", "Home Assistant (any brand)": "Home Assistant (elk merk)", "Infrared of the remote": "Infrarood van de remote", "Room, e.g. Living room": "Kamer, bijv. Woonkamer", "Your aircos": "Je airco's", "Per room: a climate entity in Home Assistant (any brand, e.g. an ESP32 module on the airco), or the remote's own infrared.": "Per kamer: een climate-entiteit in Home Assistant (elk merk, bijvoorbeeld een ESP32-module op de airco), of de infrarood van de remote zelf.", "Add airco": "Airco toevoegen", "Via Home Assistant the remote shows the modes, fan and swing settings your airco has. Infrared: the remote remembers what it sent (the airco reports nothing back).": "Via Home Assistant toont de remote de standen, ventilator en swing die jouw airco heeft. Infrarood: de remote onthoudt wat hij stuurde (de airco meldt niets terug).", "Add a tile “Airco screen” on Home to open it.": "Zet op Home een tegel “Airco-scherm” om hem te openen.", "Cooling": "Koelen", "room": "kamer", "Audio screen": "Audio-scherm", "Your speaker in Home Assistant": "Je speaker in Home Assistant", "On/off, source and volume go to this speaker. The volume keys of the remote too.": "Aan/uit, bron en volume gaan naar deze speaker. De volumetoetsen van de remote ook.", "Choose your speaker first – its sources appear here.": "Kies eerst je speaker – zijn bronnen verschijnen hier.", "Switch your speaker on – its sources then appear here.": "Zet je speaker aan – dan verschijnen zijn bronnen hier.", "Tap one below to add it. Up to 6.": "Tik hieronder op een bron om hem toe te voegen. Maximaal 6.", "Now playing (optional)": "Nu speelt (optioneel)", "The player that shows what is playing and gets play/pause and next. Empty = the speaker itself.": "De speler die laat zien wat er speelt en play/pauze en volgende krijgt. Leeg = de speaker zelf.", "— the speaker —": "— de speaker —", "Subwoofer (optional)": "Subwoofer (optioneel)", "A number entity with the subwoofer level, e.g. the KEF's.": "Een number-entiteit met het niveau van de subwoofer, bijvoorbeeld die van de KEF.", "Add a tile “Audio screen” on Home to open it.": "Zet op Home een tegel “Audio-scherm” om hem te openen.", "Switch it on with": "Aanzetten met", "On (standard)": "Aan (standaard)", "Speaker does not switch on? Choose the source it plays the TV on – choosing a source wakes it up.": "Gaat de speaker niet aan? Kies de bron waarop hij de tv speelt – een bron kiezen maakt hem wakker.", "Checking…": "Controleren…", "not checked yet": "nog niet gecontroleerd", "Switch your TV on – its inputs and apps then appear here.": "Zet je tv aan – dan verschijnen zijn ingangen en apps hier.", "NOIR app in Home Assistant": "NOIR-app in Home Assistant", "New version": "Nieuwe versie", "Restart Home Assistant": "Home Assistant herstarten", "Downloading the update…": "Update downloaden…", "Home Assistant is restarting – this page reloads by itself.": "Home Assistant herstart – deze pagina laadt daarna vanzelf opnieuw.", "Home Assistant restarts: lights, automations and the remote are offline for about a minute. Continue?": "Home Assistant herstart: lampen, automatiseringen en de remote zijn ongeveer een minuut offline. Doorgaan?", "Not installed through HACS – update it the way you installed it.": "Niet via HACS geïnstalleerd – werk hem bij zoals je hem installeerde.", "Still waiting for Home Assistant… reload this page when it is back.": "Nog steeds wachten op Home Assistant… ververs deze pagina als hij terug is.", "The Builder, its texts and how Home Assistant talks to your remotes.": "De Builder, zijn teksten en hoe Home Assistant met je remotes praat.", "Updates": "Updates", "Update": "Bijwerken", "Everything is up to date.": "Alles is up-to-date.", "Update checks both and only does what is needed. Home Assistant only restarts when NOIR Remote itself got a new version.": "Bijwerken kijkt bij allebei en doet alleen wat nodig is. Home Assistant herstart alleen als NOIR Remote zelf een nieuwe versie kreeg.", "Press Save after changing the channel.": "Druk na het wisselen op Opslaan.", "Updating the remote…": "Remote bijwerken…", "The remote is up to date.": "De remote is bijgewerkt.", "The remote takes long – NOIR Remote itself was not updated yet. Press Update again when the remote is back.": "De remote doet er lang over – NOIR Remote zelf is nog niet bijgewerkt. Druk opnieuw op Bijwerken als de remote terug is.", "Large": "Groot", "columns": "kolommen", "This device shows the same tiles as your first remote. Change something and it gets its own home screen.": "Dit apparaat toont dezelfde tegels als je eerste remote. Verander iets en het krijgt zijn eigen homescherm.", "This device has no infrared – the TV goes through Home Assistant.": "Dit apparaat heeft geen infrarood – de tv gaat via Home Assistant.", "Weather": "Weer", "Calendar": "Agenda", "Value (stock, crypto, sensor)": "Waarde (aandeel, crypto, sensor)", "TV mouse": "Muis voor de tv", "Vacuum": "Stofzuiger", "Vacuum screen": "Stofzuiger-scherm", "Music screen (Music Assistant)": "Muziek-scherm (Music Assistant)", "Music": "Muziek", "Your vacuum in Home Assistant": "Je stofzuiger in Home Assistant", "Any brand: start, pause, back to the dock, locate and the status go through Home Assistant.": "Elk merk: starten, pauzeren, terug naar het dock, zoeken en de status gaan via Home Assistant.", "Settings on the remote (optional)": "Instellingen op de remote (optioneel)", "Select entities of your vacuum – tap on the remote = next option. Start then cleans everything with them.": "Select-entiteiten van je stofzuiger – tikken op de remote = volgende stand. Start maakt dan alles schoon met die instellingen.", "Cleaning mode (vacuum / mop / both)": "Schoonmaakmodus (zuigen / dweilen / beide)", "Suction (empty = the vacuum's fan speed)": "Zuigkracht (leeg = de zuigstand van de stofzuiger)", "Mop water": "Dweilwater", "Rooms (optional)": "Kamers (optioneel)", "A tile per room cleans only that room. Up to 8.": "Een tegel per kamer maakt alleen die kamer schoon. Maximaal 8.", "Room by number": "Kamer met nummer", "Room by script": "Kamer met script", "Room number": "Kamernummer", "Room number: Dreame, Xiaomi and Roborock – NOIR picks their own action. Any other brand: a script, scene or button per room.": "Kamernummer: Dreame, Xiaomi en Roborock – NOIR kiest hun eigen actie. Elk ander merk: een script, scène of knop per kamer.", "Add a tile “Vacuum screen” on Home to open it.": "Zet op Home een tegel “Stofzuiger-scherm” om hem te openen.", "Suction": "Zuigkracht", "Mop": "Dweilen", "Dock": "Naar dock", "Locate": "Zoek", "No events": "Geen afspraken", "Extra large": "Extra groot", "Lamps on Home (tap = on/off · hold = dim)": "Lampen op Home (tik = aan/uit · vasthouden = dimmen)", "Calendar (tap = week / month)": "Agenda (tik = week / maand)", "Add lamps on the Lights tab": "Voeg lampen toe op het tabblad Verlichting", "Clock (time, date, weather)": "Klok (tijd, datum, weer)", "Values in one tile (prices)": "Waarden in één tegel (koersen)", "Now playing (Spotify, …)": "Nu speelt (Spotify, …)", "Clock": "Klok", "Prices": "Koersen", "Now playing": "Nu speelt", "Thermostat (heating / cooling)": "Thermostaat (verwarmen / koelen)", "Thermostat": "Thermostaat", "Choose up to 6 values": "Kies tot 6 waarden", "values": "waarden", "(optional)": "(optioneel)", "Button name, e.g. PS5 on/off": "Naam knop, bijv. PS5 aan/uit", "Button for this source": "Knop voor deze bron", "Pick a source on the remote: the TV screen goes one level deeper – big logo, the TV's status, on/off, mouse and these buttons. Hold Back for the sources again.": "Kies je een bron op de remote, dan gaat het TV-scherm een laag dieper – groot logo, de status van de TV, aan/uit, muis en deze knoppen. Lang Terug = weer de bronnen.", "Per tile on Home: upload your own picture. The name stays on it. TV sources: on the TV tab.": "Per tegel op Home: upload je eigen plaatje. De naam blijft erop staan. TV-bronnen: op het tabblad TV.", "Own picture: instead of the logo – upload one (the prompt on the Look tab includes your sources).": "Eigen plaatje: in plaats van het logo – upload er een (de prompt op het tabblad Uiterlijk bevat je bronnen).", "Copied – paste it in your chatbot.": "Gekopieerd – plak hem in je chatbot.", "Pictures from your chatbot": "Plaatjes uit je chatbot", "Describe a style, copy the prompt and paste it in any chatbot that makes pictures (ChatGPT, Gemini, Copilot, …). It lists every tile with the shape it has on this device. Then upload the pictures below.": "Beschrijf een stijl, kopieer de prompt en plak hem in elke chatbot die plaatjes maakt (ChatGPT, Gemini, Copilot, …). Er staat elke tegel in met de vorm die hij op dit apparaat heeft. Upload de plaatjes daarna hieronder.", "Copy prompt": "Prompt kopiëren", "Own picture (optional)": "Eigen plaatje (optioneel)", "Look": "Uiterlijk", "Upload": "Uploaden", "Accent colour": "Accentkleur", "The focus ring, selected buttons and sliders. Empty = the skin's own colour.": "De focusring, gekozen knoppen en schuifjes. Leeg = de kleur van de skin.", "Skin colour": "Kleur van de skin", "the skin's": "die van de skin", "Background": "Achtergrond", "Your tiles": "Je tegels", "Style": "Stijl", "e.g. dark film noir, gold light, minimal": "bijv. donkere film noir, gouden licht, minimaal", "Press Save – the remote fetches the pictures by itself.": "Druk op Opslaan – de remote haalt de plaatjes zelf op.", "Last builds": "Laatste versies", "Install this version": "Deze versie installeren", "No app versions found – see the Home Assistant log (NOIR app versions).": "Geen app-versies gevonden – zie het logboek van Home Assistant (NOIR app versions).", "installed": "geïnstalleerd", "Install firmware": "Firmware installeren", "Installed": "Geïnstalleerd", "Infrared via": "Infrarood via", "Remote and dock": "Remote en dock", "Both send – from anywhere in the room": "Allebei zenden – werkt overal in de kamer", "Dock only": "Alleen dock", "The dock sends – the remote need not point at the TV": "De dock zendt – de remote hoeft niet naar de tv te wijzen", "Remote only": "Alleen remote", "Only the remote's own infrared": "Alleen de infrarood van de remote zelf", "The wall panel and voice always use the dock.": "Het wandpaneel en spraak gebruiken altijd de dock.", "The device did not see this version – is it online?": "Het apparaat zag deze versie niet – is het online?", "NOIR Dock": "NOIR Dock", "Refresh sources": "Bronnen vernieuwen", "Refreshing…": "Vernieuwen…", "Sources refreshed.": "Bronnen vernieuwd.", "Could not refresh the sources": "Bronnen vernieuwen lukte niet", "IPTV channel list (optional)": "IPTV-zenderlijst (optioneel)", "Source with the list": "Bron met de lijst", "Clear the list": "Lijst wissen", "Clear the whole channel list?": "De hele zenderlijst wissen?", "The list and logos stay in Home Assistant (not on the internet). The remote only sends the channel number; Home Assistant only accepts channels from this list.": "De lijst en logo's blijven in Home Assistant (niet op internet). De remote stuurt alleen het zendernummer; Home Assistant accepteert alleen zenders uit deze lijst.", "channels loaded – press Save.": "zenders geladen – druk op Opslaan.", "TiviBro lists": "Lijsten van TiviBro", "Paired with": "Gekoppeld met", "lists": "lijsten", "channels": "zenders", "Reading…": "Lezen…", "Read the lists again": "Lijsten opnieuw lezen", "Unpair": "Ontkoppelen", "Lists come from TiviBro as you filtered them there. TiviBro has to be open on the TV to read them; the last lists stay in Home Assistant.": "De lijsten komen uit TiviBro, zoals je ze daar gefilterd hebt. TiviBro moet open staan op de tv om ze te lezen; de laatste lijsten blijven in Home Assistant.", "On the TV in TiviBro: Settings > Phone app and web editor > switch Phone app connection on, then Pair the TiviBro app. Type the code it shows here.": "Op de tv in TiviBro: Instellingen > Telefoonapp en webeditor > zet Verbinding telefoonapp aan en kies De TiviBro-app koppelen. Typ de code die hij laat zien hier.", "TV address": "Adres van de tv", "Code": "Code", "Pairing…": "Koppelen…", "Pair": "Koppelen", "The key from pairing stays in Home Assistant only.": "De sleutel van het koppelen blijft alleen in Home Assistant.", "Paired.": "Gekoppeld.", "Lists read.": "Lijsten gelezen.", "Unpair NOIR from TiviBro?": "NOIR ontkoppelen van TiviBro?", "The lists": "De lijsten", "Your TiviBro favourites as tiles with their logos on the remote: tap or OK = the TV jumps there. Your other TiviBro lists are under the button Lists on the remote.": "Je TiviBro-favorieten als tegels met logo op de remote: tikken of OK = de tv springt erheen. Je andere TiviBro-lijsten staan onder de knop Lijsten op de remote.", "channels – drag or use the arrows to change the order, × removes one. Favourites from TiviBro again replaces the list.": "zenders – sleep of gebruik de pijltjes voor de volgorde, × haalt er een weg. Opnieuw Favorieten uit TiviBro vervangt de lijst.", "Favourites from TiviBro": "Favorieten uit TiviBro", "Replace the channel list with TiviBro's favourites?": "De zenderlijst vervangen door de favorieten uit TiviBro?", "No favourites in TiviBro yet": "Nog geen favorieten in TiviBro", "Enter the TV's address, e.g. 192.168.1.20": "Vul het adres van de tv in, bijv. 192.168.1.20", "The code has 12 letters and digits (as shown on the TV)": "De code heeft 12 letters en cijfers (zoals op de tv)", "TiviBro does not answer on the TV (is the phone app connection on?)": "TiviBro antwoordt niet op de tv (staat Verbinding telefoonapp aan?)", "No TiviBro at that address": "Geen TiviBro op dat adres", "No pairing code on the TV (or it ran out): start pairing in TiviBro again": "Geen koppelcode op de tv (of hij is verlopen): start het koppelen in TiviBro opnieuw", "Wrong code": "Verkeerde code", "TiviBro already has 12 phones": "TiviBro heeft al 12 telefoons", "Too many tries: wait a minute": "Te vaak geprobeerd: wacht een minuut", "The TV did not prove it knows the code - not this TV?": "De tv kon de code niet bewijzen – een andere tv?", "Open TiviBro on the TV once, so NOIR can read its lists": "Open TiviBro één keer op de tv, dan kan NOIR de lijsten lezen", "TiviBro no longer knows NOIR: pair again in NOIR Builder": "TiviBro kent NOIR niet meer: koppel opnieuw", "The answer was not signed by this TV": "Het antwoord kwam niet van deze tv", "Not paired with TiviBro": "Niet gekoppeld met TiviBro", "The channel list is too large": "De zenderlijst is te groot", "Airco power use (W or kWh, optional)": "Airco-verbruik (W of kWh, optioneel)", "Saved this year": "Bespaard dit jaar", "the airco's heat against the same heat from gas. Without a power sensor it is estimated.": "de warmte van de airco tegen dezelfde warmte uit gas. Zonder verbruikssensor is het een schatting.", "Away until (holiday)": "Weg tot (vakantie)", "Away: the heating at 12° all day, the airco off (only on with free power). The day you come back it warms up from 10:00. Thuis on the remote ends it early; Weg on the wall panel switches it on without a date.": "Weg: de verwarming de hele dag op 12°, de airco uit (alleen aan bij gratis stroom). Op je terugkomdag warmt hij op vanaf 10:00. Thuis op de remote stopt het eerder; Weg op het wandpaneel zet het aan zonder datum.", "Smart heating": "Slim verwarmen", "Per quarter of an hour the cheapest heat: the airco or the central heating. Preheats in the cheapest hour before your window; outside it the heating goes to 7°. Net negative power price: the airco at its limit, also when nobody is home.": "Per kwartier de goedkoopste warmte: de airco of de CV. Voorverwarmen in het goedkoopste uur vóór je venster; daarbuiten gaat de verwarming naar 7°. Netto negatieve stroomprijs: de airco op zijn grens, ook als er niemand thuis is.", "Now": "Nu", "Room temperature": "Kamertemperatuur", "Outside temperature": "Buitentemperatuur", "Power price now (all-in, €/kWh)": "Stroomprijs nu (all-in, €/kWh)", "Gas price (€/m³)": "Gasprijs (€/m³)", "Central heating": "CV", "Airco": "Airco", "Warm": "Warm", "Cool (summer)": "Koel (zomer)", "Workdays from": "Werkdagen vanaf", "Weekend from": "Weekend vanaf", "Until": "Tot", "Thuis / Eco on the remote: today the window starts now. Uit / All off: no window today. Prices ahead come from EnergyZero (add it in Home Assistant).": "Thuis / Eco op de remote: vandaag begint het venster nu. Uit / Alles uit: vandaag geen venster. De prijzen vooruit komen van EnergyZero (voeg die toe in Home Assistant).", "By hand": "Met de hand", "You press Update": "Jij drukt op Bijwerken", "By itself": "Vanzelf", "Each new build right away": "Elke nieuwe versie meteen", "By itself: a new build installs itself within 10 minutes – first the app (Home Assistant restarts, about a minute), then the wall panel, the dock and a remote that is awake.": "Vanzelf: een nieuwe versie installeert zichzelf binnen 10 minuten – eerst de app (Home Assistant herstart, ongeveer een minuut), daarna het wandpaneel, de dock en een remote die wakker is."};
let LANG = "nl";
let PACKS = {};   // de/fr/es... from NOIR Remote (languages/*.json): {builder: {English: text}, remote: {Dutch: text}}
const L = (en) => (LANG === "nl" ? NL[en] : PACKS[LANG]?.builder?.[en]) || en;
// texts in the remote preview: written as on the remote (nl, en); other languages from the pack's remote texts
const P = (nl, en) => LANG === "nl" ? nl : LANG === "en" ? en : (PACKS[LANG]?.remote?.[nl] || en);
const esc = (s) => String(s ?? "").replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
const haIcon = (i) => ({ "noir:tv": "mdi:television", "noir:audio": "mdi:waveform", "noir:licht": "mdi:floor-lamp-outline", "noir:scenes": "mdi:layers-outline" }[i] || i || "mdi:square-rounded-outline");

const CSS = `
:host { display:block; height:100%; overflow-y:auto; -webkit-overflow-scrolling:touch; background:var(--primary-background-color); color:var(--primary-text-color); font-family:var(--paper-font-body1_-_font-family, Roboto, sans-serif); }
.wrap { max-width:1200px; padding:20px 24px; }
.top { display:flex; align-items:center; gap:4px; } h1 { margin:0 0 2px; font-size:24px; font-weight:600; } .sub { margin:0 0 16px; color:var(--secondary-text-color); }
.tabs { display:flex; gap:6px; flex-wrap:wrap; margin-bottom:16px; }
.tab { display:inline-flex; align-items:center; gap:7px; padding:8px 15px; border-radius:999px; border:1px solid var(--divider-color); background:var(--card-background-color); color:var(--primary-text-color); font:inherit; cursor:pointer; }
.tab ha-icon { --mdc-icon-size:18px; opacity:.8; } .tab.on { background:var(--primary-text-color); color:var(--card-background-color); border-color:var(--primary-text-color); font-weight:600; }
.main { display:flex; gap:26px; align-items:flex-start; flex-wrap:wrap; } .phone { flex:none; display:flex; flex-direction:column; align-items:center; position:sticky; top:8px; }
.hint { color:var(--secondary-text-color); margin-top:8px; font-size:12px; } .ed { flex:1 1 520px; min-width:0; }
.card { border:1px solid var(--divider-color); border-radius:14px; padding:14px 16px; margin-bottom:12px; background:var(--card-background-color); }
.card h3 { margin:0 0 4px; font-size:15px; } .card > p { margin:0 0 10px; color:var(--secondary-text-color); font-size:13px; }
.row { display:grid; gap:8px; align-items:center; padding:6px 0; border-top:1px solid var(--divider-color); }
.row.home { grid-template-columns:52px 1fr 1.3fr 1.3fr 84px 100px; } .row.lights { grid-template-columns:1fr 1.6fr 120px 100px; }
.row.scenes { grid-template-columns:52px 1fr 1.6fr 100px; } .row.iptv { grid-template-columns:44px 1fr 120px 100px; padding:4px 0; } .row.apps { grid-template-columns:60px 1fr 1fr 100px; }
.chips { display:flex; flex-wrap:wrap; gap:6px; margin-top:10px; } .chip { display:inline-flex; align-items:center; gap:4px; padding:6px 11px; border-radius:999px; border:1px dashed var(--divider-color); background:transparent; color:var(--primary-text-color); font:inherit; font-size:13px; cursor:pointer; } .chip:disabled { opacity:.4; } .chip ha-icon { --mdc-icon-size:16px; } 
.row.head { border-top:0; font-size:11px; text-transform:uppercase; letter-spacing:.05em; color:var(--secondary-text-color); padding-bottom:0; }
.row.sel { background:rgba(59,130,246,.10); border-radius:10px; box-shadow:inset 3px 0 0 #3b82f6; }
input, select { width:100%; box-sizing:border-box; min-width:0; padding:7px 9px; border-radius:9px; border:1px solid var(--divider-color); background:var(--secondary-background-color, #111); color:var(--primary-text-color); font:inherit; }
input[type=checkbox] { width:auto; }
.ico { position:relative; display:inline-flex; align-items:center; justify-content:center; width:44px; height:34px; border-radius:9px; border:1px solid var(--divider-color); }
.ico select { position:absolute; inset:0; opacity:0; cursor:pointer; } .ico ha-icon { --mdc-icon-size:20px; }
.acts { display:flex; gap:2px; justify-content:flex-end; } .muted { color:var(--secondary-text-color); }
button.i { width:30px; height:30px; border-radius:8px; border:0; background:transparent; color:var(--primary-text-color); cursor:pointer; display:inline-flex; align-items:center; justify-content:center; }
button.i:disabled { opacity:.3; cursor:default; } button.i ha-icon { --mdc-icon-size:18px; }
.grip { width:24px; height:30px; display:inline-flex; align-items:center; justify-content:center; cursor:grab; touch-action:none; color:var(--secondary-text-color); } .grip ha-icon { --mdc-icon-size:18px; }
[data-drag] { touch-action:none; user-select:none; -webkit-user-select:none; } .dragging { opacity:.45; } .dropto { outline:2px dashed #6aa8ff !important; outline-offset:1px; }
.btn { display:inline-flex; align-items:center; gap:6px; padding:8px 14px; border-radius:10px; border:1px solid var(--divider-color); background:transparent; color:var(--primary-text-color); font:inherit; cursor:pointer; }
.btn:disabled { opacity:.45; cursor:default; }
.field { display:block; margin:8px 0; } .field > span { display:block; font-size:12px; opacity:.7; margin-bottom:3px; }
.btn.primary { background:var(--primary-color); border-color:var(--primary-color); color:#fff; font-weight:600; } .btn ha-icon { --mdc-icon-size:18px; }
.bar { display:flex; gap:10px; align-items:center; margin-top:4px; } .note { color:var(--secondary-text-color); font-size:12px; margin:8px 0 0; }
.dirty { color:#f59e0b; font-size:13px; } .ok { color:#22c55e; font-size:13px; }
code { background:rgba(127,127,127,.15); padding:1px 5px; border-radius:5px; }
pre { background:rgba(127,127,127,.12); padding:10px 12px; border-radius:10px; overflow:auto; font-size:12px; }
.noirv { position:relative; width:240px; height:320px; background:radial-gradient(120% 90% at 85% 15%, #2a2c31 0%, #0b0c0f 45%, #07080a 100%); border-radius:10px; overflow:hidden; color:#f2f3f5; font-family:Inter,Roboto,sans-serif; box-shadow:0 0 0 8px #15171b, 0 6px 24px rgba(0,0,0,.5); margin:8px; }
.nvbar { position:absolute; left:12px; right:12px; top:5px; display:flex; font-size:12px; color:#b6bac3; } .nvbar span { flex:1; }
.nvbody { position:absolute; left:12px; top:30px; width:216px; height:236px; overflow:hidden; }
.nvt { position:absolute; left:0; top:5px; font-size:16px; font-weight:500; } .nvs { position:absolute; left:0; top:30px; font-size:12px; color:#969aa3; }
.nvk { position:absolute; box-sizing:border-box; background:linear-gradient(#1a1c20,#101114); border:1px solid rgba(56,60,67,.45); border-radius:13px; display:flex; align-items:center; gap:7px; padding:0 10px; font-size:12px; color:#e4e7ec; overflow:hidden; cursor:pointer; }
.nvk.big { flex-direction:column; align-items:flex-start; justify-content:space-between; padding:8px 12px 7px; border-radius:16px; font-size:14px; }
.nvk b { font-weight:400; white-space:nowrap; overflow:hidden; text-overflow:ellipsis; max-width:100%; } .nvk ha-icon { --mdc-icon-size:20px; opacity:.82; }
.nvk.sel { outline:2px solid #6aa8ff; outline-offset:1px; } .nvk.off { color:#9aa0a8; }
.nvfoot { position:absolute; left:12px; right:12px; top:270px; height:42px; display:flex; gap:8px; }
.nvfoot .nvk { position:relative; flex:1; justify-content:center; background:rgba(16,18,22,.7); border-radius:14px; cursor:default; }
.modes { display:grid; grid-template-columns:1fr 1fr; gap:12px; }
.mode { border:2px solid var(--divider-color); border-radius:16px; padding:18px; cursor:pointer; background:var(--card-background-color); }
.mode.on { border-color:var(--primary-color); background:color-mix(in srgb, var(--primary-color) 10%, var(--card-background-color)); }
.mode ha-icon { --mdc-icon-size:32px; } .mode b { display:block; font-size:17px; margin:8px 0 2px; } .mode span { color:var(--secondary-text-color); font-size:13px; }
details summary { cursor:pointer; color:var(--secondary-text-color); font-size:13px; padding:4px 0; }
@media (max-width:900px) { .row.home { grid-template-columns:48px 1fr 1fr; } .phone { position:static; } }
`;

const verCmp = (a, b) => {   // "0.7.9" vs "0.7.10"
  const x = String(a).split(".").map(Number), y = String(b).split(".").map(Number);
  for (let i = 0; i < 3; i++) if ((x[i] || 0) !== (y[i] || 0)) return (x[i] || 0) - (y[i] || 0);
  return 0;
};

class NoirBuilder extends HTMLElement {
  constructor() {
    super();
    this.attachShadow({ mode: "open" });
    this.s = { tab: "home", sel: null, model: null, dirty: false, msg: "", device: "" };
    this.shadowRoot.addEventListener("click", (e) => this._click(e));
    this.shadowRoot.addEventListener("change", (e) => this._change(e));
    this.shadowRoot.addEventListener("pointerdown", (e) => this._dragStart(e));
  }
  // Drag: a tile in the preview onto another tile swaps the two; a list row by its grip onto another row moves it
  // there (mouse and touch). A short press stays a click.
  _dragStart(e) {
    const src = e.target.closest("[data-drag]");
    if (!src || e.button > 0) return;
    const l = src.dataset.drag, i = Number(src.dataset.i), x0 = e.clientX, y0 = e.clientY;
    let on = false, to = null;
    const target = (x, y) => {
      const el = this.shadowRoot.elementFromPoint(x, y);
      const t = el?.closest("[data-drag]") || el?.closest(".row")?.querySelector("[data-drag]");
      return t && t.dataset.drag === l && Number(t.dataset.i) !== i ? t : null;
    };
    const mark = (t) => {
      const box = (x) => x?.closest(".row") || x;
      if (to) box(to).classList.remove("dropto");
      to = t;
      if (to) box(to).classList.add("dropto");
    };
    const move = (ev) => {
      if (!on && Math.hypot(ev.clientX - x0, ev.clientY - y0) < 6) return;
      if (!on) { on = true; (src.closest(".row") || src).classList.add("dragging"); }
      ev.preventDefault();
      mark(target(ev.clientX, ev.clientY));
    };
    const up = () => {
      window.removeEventListener("pointermove", move);
      window.removeEventListener("pointerup", up);
      window.removeEventListener("pointercancel", up);
      (src.closest(".row") || src).classList.remove("dragging");
      const t = to;
      mark(null);
      if (!on) return;
      this._dragged = true;   // the click that follows the drop is not a pick
      setTimeout(() => { this._dragged = false; }, 0);
      if (t) this._moveItem(l, i, Number(t.dataset.i), src.classList.contains("nvk"));
    };
    window.addEventListener("pointermove", move, { passive: false });
    window.addEventListener("pointerup", up);
    window.addEventListener("pointercancel", up);
  }
  _moveItem(l, i, j, swap = false) {
    const arr = this._list_(l);
    if (!arr || i === j || i < 0 || j < 0 || i >= arr.length || j >= arr.length) return;
    if (swap) {
      [arr[i], arr[j]] = [arr[j], arr[i]];
      if (this.s.sel === i) this.s.sel = j;
      else if (this.s.sel === j) this.s.sel = i;
      this._touch();
      this._render();
      return;
    }
    arr.splice(j, 0, arr.splice(i, 1)[0]);
    if (this.s.sel === i) this.s.sel = j;
    else if (this.s.sel != null && (this.s.sel - i) * (this.s.sel - j) <= 0) this.s.sel += i < j ? -1 : 1;
    this._touch();
    this._render();
  }
  set hass(h) {
    const first = !this._hass;
    this._hass = h;
    if (first) { this._load(); return; }
    if (!this._painted) { this._render(); return; }
    // TV tab: redraw when the TV switches on/off, so its inputs appear (not while you are typing)
    const e = this.s.tab === "tv" ? this.s.model?.tv?.entity : this.s.tab === "audio" ? this.s.model?.audio?.speaker : this.s.tab === "remote" ? this._fwEntity() : "", st = e && h.states[e];
    const at = st?.attributes || {};
    const sig = st ? `${e}|${st.state}|${(at.source_list || []).length}|${at.source || ""}|${at.in_progress}|${at.update_percentage}|${at.installed_version}` : "";
    if (sig !== this._tvSig) {
      this._tvSig = sig;
      if (e && !this.shadowRoot.activeElement) this._render();
    }
  }
  set panel(p) { this._panel = p; }
  set narrow(n) { const was = this._narrow; this._narrow = n; if (was !== n && this._painted) this._render(); }

  async _load() {
    try {
      const r = await this._hass.callWS({ type: "noir_remote/get" });
      this.s.model = r.model; this.s.device = r.device;
      this.s.devices = r.devices?.length ? r.devices : [{ name: r.device, primary: true, board: "rev6", w: 240, h: 320, caps: ["touch", "keys", "ir", "battery"] }];
      this.s.boards = r.boards || {}; this.s.dock = !!r.dock; this.s.dockName = r.dock_name || "";
      if (!this.s.devices.some((d) => d.name === this.s.dev)) this.s.dev = this.s.devices[0].name;
      this._hacs(false).then(() => this._render()); this.s.profiles = r.profiles || []; this.s.aircoIr = r.airco_ir || []; this.s.languages = r.languages || []; PACKS = r.packs || {}; this.s.logos = r.logos || [];
    } catch (e) { this.s.msg = `Could not load: ${e.message || e}`; }
    this._render();
  }
  async _save() {
    try {
      await this._hass.callWS({ type: "noir_remote/save", model: this.s.model });
      this.s.dirty = false; this.s.msg = L("Saved – the remote updates in a few seconds.");
    } catch (e) { this.s.msg = `Save failed: ${e.message || e}`; }
    this._render();
  }
  _touch() { this.s.dirty = true; this.s.msg = ""; }
  async _test(key) {   // the remote sends one code of the chosen profile
    this.s.testErr = false; this.s.testMsg = "…"; this._render();
    try {
      await this._hass.callWS({ type: "noir_remote/test", profile: this.s.model.tv.profile, key, device: this._has("ir") ? this._dev().name : this.s.device });
      this.s.testMsg = L("Sent – did your TV react?");
    } catch (e) { this.s.testErr = true; this.s.testMsg = e.message || String(e); }
    this._render();
  }
  async _addSource(source) {   // from the TV's source list, logo guessed by NOIR Remote
    const apps = this.s.model.tv.apps = this.s.model.tv.apps || [];
    if (apps.length >= 8) return;
    let logo = "";
    if (source) { try { logo = (await this._hass.callWS({ type: "noir_remote/logo", names: [source] })).logos[0] || ""; } catch (e) { /* no logo */ } }
    apps.push({ name: (source || L("Name")).slice(0, 20), source, logo });
    this._touch(); this._render();
  }

  // ---- devices: every NOIR device its own home screen; the Builder hides what the chosen one can't do ----
  _dev() {
    const ds = this.s.devices || [];
    return ds.find((d) => d.name === this.s.dev) || ds[0] || { name: this.s.device, primary: true, w: 240, h: 320, caps: ["touch", "keys", "ir", "battery"] };
  }
  _has(cap) { return (this._dev().caps || []).includes(cap); }
  // home tiles of the chosen device; make = it gets its own list now (a copy of the first remote's)
  _tiles(make) {
    const m = this.s.model, d = this._dev();
    if (d.primary) return m.tiles;
    const own = m.devices?.[d.name];
    if (own) return own.tiles;
    if (!make) return m.tiles;
    m.devices = m.devices || {};
    m.devices[d.name] = { tiles: JSON.parse(JSON.stringify(m.tiles)) };
    return m.devices[d.name].tiles;
  }
  // the same grid as the firmware (noir-ui.h Layout/Grid): dp, columns and row height from the screen size
  _grid(w, h) {
    const u = Math.max(1, Math.min(2, 1 + (Math.min(w, h) - 240) / 700)), wd = Math.round(w / u), hd = Math.round(h / u);
    const full = wd - 24, cols = Math.max(2, Math.min(6, Math.floor((full + 8) / 104)));
    const cw = Math.floor((full - (cols - 1) * 8) / cols), rh = Math.max(56, Math.floor(cw * (cols >= 3 ? 0.8 : 0.54)));
    return { wd, hd, full, cols, cw, rh, big: wd >= 400 && hd >= 380 };
  }
  _place(tiles, g) {   // left to right, top to bottom, no back-filling (like the firmware)
    const used = [], out = [];
    let r = 0, c = 0, q = 0, qp = null;   // quarters: up to four in a row share one cell (2 x 2), like the firmware
    const free = (r0, c0, sc, sr) => c0 + sc <= g.cols && [...Array(sr).keys()].every((y) => [...Array(sc).keys()].every((x) => !(used[r0 + y] || [])[c0 + x]));
    for (const t of tiles) {
      if (t.size === "quarter" && qp && q < 4) {
        const hw = Math.floor((qp.w - 8) / 2), hh = Math.floor((qp.h - 6) / 2);
        out.push({ x: qp.x + (q % 2) * (hw + 8), y: qp.y + Math.floor(q / 2) * (hh + 6), w: hw, h: hh, q: true });
        q++;
        continue;
      }
      const sc = Math.min(["half", "quarter"].includes(t.size) || !t.size ? 1 : t.size === "xlarge" ? 3 : 2, g.cols), sr = t.size === "large" || t.size === "xlarge" ? 2 : 1;
      while (!free(r, c, sc, sr)) { if (++c >= g.cols) { c = 0; r++; } }
      for (let y = r; y < r + sr; y++) { used[y] = used[y] || []; for (let x = c; x < c + sc; x++) used[y][x] = 1; }
      const cell = { x: c * (g.cw + 8), y: r * (g.rh + 6), w: sc * g.cw + (sc - 1) * 8, h: sr * g.rh + (sr - 1) * 6 };
      if (t.size === "quarter") {   // a new cell for quarters: this one top left
        qp = cell; q = 1;
        out.push({ x: cell.x, y: cell.y, w: Math.floor((cell.w - 8) / 2), h: Math.floor((cell.h - 6) / 2), q: true });
      } else { qp = null; q = 0; out.push(cell); }
      c += sc; if (c >= g.cols) { c = 0; r++; }
    }
    return out;
  }
  _devBar() {
    const ds = this.s.devices || [];
    if (ds.length < 2) return "";
    return `<div class="tabs devs">${ds.map((d) => `<button class="tab ${d.name === this._dev().name ? "on" : ""}" data-a="dev" data-v="${esc(d.name)}">
      <ha-icon icon="${(d.caps || []).includes("battery") ? "mdi:remote" : "mdi:tablet"}"></ha-icon>${esc(d.name)}
      <small style="opacity:.6;margin-left:4px">${esc(this.s.boards?.[d.board]?.name || d.board || "")} · ${d.w}×${d.h}</small></button>`).join("")}</div>`;
  }

  // ---- helpers ----
  _ents(doms) {
    const st = this._hass?.states || {};
    // in the order of doms (e.g. the weather before the hundreds of sensors), then by name
    const at = (e) => doms.indexOf(e.split(".")[0]);
    return Object.keys(st).filter((e) => at(e) >= 0).sort((a, b) => at(a) - at(b) || (a < b ? -1 : a > b ? 1 : 0));
  }
  _list(id, doms) {
    const st = this._hass?.states || {};
    return `<datalist id="${id}">${this._ents(doms).map((e) => `<option value="${esc(e)}">${esc(st[e]?.attributes?.friendly_name || e)}</option>`).join("")}</datalist>`;
  }
  _sel(f, val, doms, attrs, empty = L("— none —")) {
    const st = this._hass?.states || {};
    const all = this._ents(doms);
    if (val && !all.includes(val)) all.unshift(val);
    return `<select ${attrs} data-f="${f}"><option value="">${empty}</option>${all.map((e) => `<option value="${esc(e)}" ${e === val ? "selected" : ""}>${esc(st[e]?.attributes?.friendly_name || e)} · ${esc(e)}${this._hass?.entities?.[e]?.platform === "music_assistant" ? " · Music Assistant" : ""}</option>`).join("")}</select>`;
  }
  _icon(f, val, attrs) {
    const list = ICONS.includes(val) || !val ? ICONS : [val, ...ICONS];
    return `<span class="ico"><ha-icon icon="${esc(haIcon(val))}"></ha-icon><select ${attrs} data-f="${f}" title="${L("Icon")}">${list.map((x) => `<option value="${esc(x)}" ${x === val ? "selected" : ""}>${esc(x.replace(/^mdi:/, ""))}</option>`).join("")}</select></span>`;
  }
  _acts(list, i, len) {
    return `<span class="acts"><span class="grip" data-drag="${list}" data-i="${i}" title="${L("Drag")}"><ha-icon icon="mdi:drag"></ha-icon></span>
      <button class="i" data-a="up" data-l="${list}" data-i="${i}" ${i === 0 ? "disabled" : ""} title="${L("Up")}"><ha-icon icon="mdi:arrow-up"></ha-icon></button>
      <button class="i" data-a="down" data-l="${list}" data-i="${i}" ${i === len - 1 ? "disabled" : ""} title="${L("Down")}"><ha-icon icon="mdi:arrow-down"></ha-icon></button>
      <button class="i" data-a="del" data-l="${list}" data-i="${i}" title="${L("Remove")}"><ha-icon icon="mdi:close"></ha-icon></button></span>`;
  }
  _phone(title, inner, g, bare = false) {   // g = grid of the chosen device (Home); without it the remote's 240 x 320
    // bare: Home on a big screen - like the firmware, no Back / Home bar there
    const now = new Date(), clock = `${String(now.getHours()).padStart(2, "0")}:${String(now.getMinutes()).padStart(2, "0")}`;
    const box = g ? `width:${g.wd}px;height:${g.hd}px` : "", body = g ? `width:${g.full}px;height:${g.hd - (bare ? 36 : 84)}px` : "";
    const foot = g ? `top:${g.hd - 50}px;left:${(g.wd - 216) / 2}px;right:auto;width:216px` : "";
    const bgp = this._thumb(this.s.model.look?.bg);
    const v = `<div class="noirv" style="${box}${bgp ? `;background:linear-gradient(rgba(0,0,0,.25),rgba(0,0,0,.25)),url(${bgp}) center/cover` : ""}"><div class="nvbar">${bare ? `<span></span><ha-icon icon="mdi:cog" style="--mdc-icon-size:16px"></ha-icon>` : `<span>${clock}</span>82%`}</div>
      <div class="nvbody" style="${body}">${title}${inner}</div>
      ${bare ? "" : `<div class="nvfoot" style="${foot}"><span class="nvk"><ha-icon icon="mdi:arrow-left"></ha-icon>${P("Terug", "Back")}</span><span class="nvk"><ha-icon icon="mdi:home"></ha-icon>${P("Thuis", "Home")}</span></div>`}</div>`;
    if (!g || g.wd <= 260) return v;
    const k = Math.min(1, 380 / g.wd);   // a big screen, scaled to fit next to the editor
    return `<div style="width:${Math.round((g.wd + 16) * k)}px;height:${Math.round((g.hd + 16) * k)}px"><div style="transform:scale(${k});transform-origin:top left">${v}</div></div>`;
  }

  _list_(l) { const m = this.s.model; return l === "iptv" ? this._iptv().channels : l === "apps" ? m.tv.apps : l === "asrc" ? m.audio.sources : l === "units" ? m.airco.units : l === "vrooms" ? this._vac().rooms : l === "tiles" ? this._tiles(true) : m[l]; }

  // ---- tabs ----
  _airco() {
    const units = this.s.model.airco.units, st = this._hass?.states || {};
    const climates = this._ents(["climate"]);
    const ctl = (i, val) => `<select data-l="units" data-i="${i}" data-f="control">
        <option value="">${L("— choose —")}</option>
        <optgroup label="${L("Home Assistant (any brand)")}">${climates.map((e) => `<option value="${esc(e)}" ${e === val ? "selected" : ""}>${esc(st[e]?.attributes?.friendly_name || e)} · ${esc(e)}</option>`).join("")}</optgroup>
        ${this._has("ir") || String(val).startsWith("ir:") ? `<optgroup label="${L("Infrared of the remote")}">${(this.s.aircoIr || []).map((p) => `<option value="ir:${esc(p.key)}" ${"ir:" + p.key === val ? "selected" : ""}>${esc(p.name)}</option>`).join("")}</optgroup>` : ""}</select>`;
    const rows = units.map((x, i) => `<div class="row lights">
      <input data-l="units" data-i="${i}" data-f="name" value="${esc(x.name)}" maxlength="16" placeholder="${L("Room, e.g. Living room")}">
      ${ctl(i, x.control)}<span></span>${this._acts("units", i, units.length)}</div>`).join("");
    // preview: design B - dial arc around the temperature of the first unit
    const u0 = units[0], c0 = u0 && st[u0.control], on = c0 && c0.state !== "off";
    const t = c0?.attributes?.temperature ?? 21, room = c0?.attributes?.current_temperature;
    const pct = Math.max(0, Math.min(1, (t - 16) / 14)), len = 270 * pct;
    const arc = `<svg width="104" height="104" viewBox="0 0 104 104" style="position:absolute;left:56px;top:40px">
      <circle cx="52" cy="52" r="48" fill="none" stroke="#383c43" stroke-width="4" stroke-dasharray="226.2 301.6" transform="rotate(135 52 52)" stroke-linecap="round"/>
      <circle cx="52" cy="52" r="48" fill="none" stroke="#9fd8f0" stroke-width="5" stroke-dasharray="${(226.2 * len / 270).toFixed(1)} 301.6" transform="rotate(135 52 52)" stroke-linecap="round" opacity="${on || !c0 ? 1 : .35}"/></svg>`;
    const modes = ["mdi:alpha-a-circle-outline", "mdi:snowflake", "mdi:water", "mdi:fan", "mdi:white-balance-sunny"].map((ic, n) =>
      `<span class="nvk" style="left:${n * 44}px;top:152px;width:38px;height:32px;justify-content:center;${n === 1 ? "background:#9fd8f0;color:#07080a;border-color:#9fd8f0" : ""}"><ha-icon icon="${ic}" style="--mdc-icon-size:18px"></ha-icon></span>`).join("");
    const preview = this._phone(`<b class="nvt">${esc(units.length > 1 && u0?.name ? u0.name : "Airco")}</b><small class="nvs">${on ? L("Cooling") : L("Off")}${room != null ? ` · ${L("room")} ${Math.round(room)}°` : ""}</small>`,
      `${arc}<b style="position:absolute;left:58px;top:68px;width:100px;text-align:center;font-size:40px;font-weight:300">${Math.round(t)}°</b>
       <span class="nvk" style="left:0;top:70px;width:44px;height:44px;border-radius:22px;justify-content:center"><ha-icon icon="mdi:minus"></ha-icon></span>
       <span class="nvk" style="left:172px;top:70px;width:44px;height:44px;border-radius:22px;justify-content:center"><ha-icon icon="mdi:plus"></ha-icon></span>${modes}
       <span class="nvk" style="left:0;top:194px;width:104px;height:30px;border-radius:15px;justify-content:center;gap:6px"><ha-icon icon="mdi:fan" style="--mdc-icon-size:16px"></ha-icon>Auto</span>
       <span class="nvk" style="left:112px;top:194px;width:104px;height:30px;border-radius:15px;justify-content:center;gap:6px"><ha-icon icon="mdi:arrow-oscillating" style="--mdc-icon-size:16px"></ha-icon>Swing</span>`);
    const c1 = `<div class="card"><h3>1 · ${L("Your aircos")}</h3>
      <p>${L("Per room: a climate entity in Home Assistant (any brand, e.g. an ESP32 module on the airco), or the remote's own infrared.")}</p>
      ${rows}<div class="bar" style="margin-top:8px"><button class="btn" data-a="add" data-l="units" ${units.length >= 4 ? "disabled" : ""}><ha-icon icon="mdi:plus"></ha-icon>${L("Add airco")}</button></div>
      <p class="note">${L("Via Home Assistant the remote shows the modes, fan and swing settings your airco has. Infrared: the remote remembers what it sent (the airco reports nothing back).")}</p></div>`;
    // smart heating / cooling (smart.py): airco or central heating, whichever is cheapest
    const sm = this.s.model.smart || (this.s.model.smart = { on: false }), at = `data-l="smart" data-i="0"`;
    const f = (k, label, doms) => `<label class="field"><span>${L(label)}</span>${this._sel(k, sm[k] || "", doms, at)}</label>`;
    const n = (k, label, d, lo, hi) => `<label class="field"><span>${L(label)}</span><input type="number" ${at} data-f="${k}" value="${esc(sm[k] ?? d)}" min="${lo}" max="${hi}" step="0.5"></label>`;
    const tm = (k, label, d) => `<label class="field"><span>${L(label)}</span><input type="time" ${at} data-f="${k}" value="${esc(sm[k] || d)}"></label>`;
    const now = st["sensor.noir_slim_verwarmen"];
    const c2 = `<div class="card"><h3>2 · ${L("Smart heating")}</h3>
      <p>${L("Per quarter of an hour the cheapest heat: the airco or the central heating. Preheats in the cheapest hour before your window; outside it the heating goes to 7°. Net negative power price: the airco at its limit, also when nobody is home.")}</p>
      <label><input type="checkbox" ${at} data-f="on" ${sm.on ? "checked" : ""}> ${L("On")}</label>
      ${sm.on && now ? `<p class="note">${L("Now")}: <b>${esc(now.state)}</b></p>` : ""}
      ${f("room", "Room temperature", ["sensor"])}${f("outside", "Outside temperature", ["weather", "sensor"])}
      ${f("price", "Power price now (all-in, €/kWh)", ["sensor"])}${f("gas", "Gas price (€/m³)", ["sensor"])}
      ${f("ac_power", "Airco power use (W or kWh, optional)", ["sensor"])}
      ${f("cv", "Central heating", ["climate"])}${f("airco", "Airco", ["climate"])}
      <div class="bar">${n("warm", "Warm", 20, 15, 24)}${n("cool", "Cool (summer)", 20, 18, 28)}</div>
      <div class="bar">${tm("work", "Workdays from", "15:00")}${tm("weekend", "Weekend from", "13:00")}${tm("end", "Until", "23:30")}</div>
      <p class="note">${L("Saved this year")}: <b>${esc(this._hass?.states?.["sensor.noir_bespaard"]?.state ?? "-")} €</b> · ${L("the airco's heat against the same heat from gas. Without a power sensor it is estimated.")}</p>
      <div class="bar"><label class="field"><span>${L("Away until (holiday)")}</span><input type="date" ${at} data-f="away_until" value="${esc(sm.away_until || "")}"></label></div>
      <p class="note">${L("Away: the heating at 12° all day, the airco off (only on with free power). The day you come back it warms up from 10:00. Thuis on the remote ends it early; Weg on the wall panel switches it on without a date.")}</p>
      <p class="note">${L("Thuis / Eco on the remote: today the window starts now. Uit / All off: no window today. Prices ahead come from EnergyZero (add it in Home Assistant).")}</p></div>`;
    return { preview, hint: L("Add a tile “Airco screen” on Home to open it."), body: c1 + c2 };
  }
  _audio() {
    const au = this.s.model.audio, at = `data-l="audio" data-i="0"`, st = this._hass?.states || {};
    const sp = st[au.speaker];
    // like the TV: remember the speaker's source list (some only report it while on)
    const ck = `noir_sources_${au.speaker}`;
    let list = sp?.attributes?.source_list || [];
    try { if (list.length) localStorage.setItem(ck, JSON.stringify(list)); else list = JSON.parse(localStorage.getItem(ck) || "[]"); } catch (e) { /* storage blocked */ }
    const used = new Set(au.sources.map((x) => x.source));
    const on = sp && !["off", "standby", "unavailable", "unknown"].includes(sp.state);
    const name = sp?.attributes?.friendly_name || P("Speaker", "Speaker");
    // preview: status, now playing, source buttons (3 per row)
    const btns = au.sources.map((x, n) => `<span class="nvk" style="left:${(n % 3) * 74}px;top:${150 + Math.floor(n / 3) * 38}px;width:68px;height:32px;justify-content:center;${on && sp.attributes.source === x.source ? "border-color:#bfc2c9" : ""}">${esc(x.name)}</span>`).join("");
    const preview = this._phone(`<b class="nvt">Audio</b><small class="nvs">${esc(name)} · ${on ? esc(sp.attributes.source || P("aan", "on")) : P("uit", "off")}</small>`,
      `<span class="nvk" style="left:0;top:52px;width:216px;height:76px;align-items:flex-start;flex-direction:column;justify-content:center;padding-left:12px;box-sizing:border-box"><b style="font-size:13px">${esc(sp?.attributes?.media_title || P("Niets aan het afspelen", "Nothing playing"))}</b><small style="color:#969aa3">${esc(sp?.attributes?.media_artist || "")}</small></span>${btns}`);
    const c1 = `<div class="card"><h3>1 · ${L("Your speaker in Home Assistant")}</h3>${this._sel("speaker", au.speaker, ["media_player"], at)}
      <p class="note">${L("On/off, source and volume go to this speaker. The volume keys of the remote too.")}</p></div>`;
    const rows = au.sources.map((x, i) => `<div class="row lights">
      <input data-l="asrc" data-i="${i}" data-f="name" value="${esc(x.name)}" maxlength="14" placeholder="${L("Name")}">
      <span class="muted" title="${L("Source")}">${esc(x.source)}</span><span></span>${this._acts("asrc", i, au.sources.length)}</div>`).join("");
    const chips = !au.speaker ? `<p class="note">${L("Choose your speaker first – its sources appear here.")}</p>`
      : !list.length ? `<p class="note">${L("Switch your speaker on – its sources then appear here.")}</p>`
      : `<div class="chips">${list.filter((x) => !used.has(x)).map((x) => `<button class="chip" data-a="addasrc" data-v="${esc(x)}" ${au.sources.length >= 6 ? "disabled" : ""}><ha-icon icon="mdi:plus"></ha-icon>${esc(x)}</button>`).join("")}</div>`;
    const c2 = `<div class="card"><h3>2 · ${L("Sources on your remote")}</h3><p>${L("Tap one below to add it. Up to 6.")}</p>${rows}${chips}</div>`;
    const c3 = `<div class="card"><h3>3 · ${L("Now playing (optional)")}</h3><p>${L("The player that shows what is playing and gets play/pause and next. Empty = the speaker itself.")}</p>
      ${this._sel("music", au.music, ["media_player"], at, L("— the speaker —"))}</div>`;
    const c4 = `<div class="card"><h3>4 · ${L("Subwoofer (optional)")}</h3><p>${L("A number entity with the subwoofer level, e.g. the KEF's.")}</p>
      ${this._sel("sub", au.sub, ["number", "input_number"], at)}</div>`;
    return { preview, hint: L("Add a tile “Audio screen” on Home to open it."), body: c1 + c2 + c3 + c4 };
  }
  // ---- Look: your accent colour (the focus ring keeps it with every skin), background and tile pictures (uploads).
  // Pictures live in Home Assistant (images.py); the remote shows them with skin "Eigen / Custom".
  _lookM() {
    const m = this.s.model;
    m.look ||= { accent: "", bg: "", prompt: "" };
    return m.look;
  }
  _events(entity) {   // the coming week of a calendar, for the preview (asked once, drawn again when it is there)
    if (!entity) return [];
    this.s.cal ||= {};
    if (this.s.cal[entity] === undefined) {
      this.s.cal[entity] = [];
      this._hass.callService("calendar", "get_events", { entity_id: entity, duration: { days: 7 } }, undefined, false, true).then((r) => {
        const loc = { nl: "nl-NL", de: "de-DE", fr: "fr-FR", es: "es-ES" }[this.s.model.lang] || "en-GB", today = new Date().toDateString();
        this.s.cal[entity] = ((r?.response || {})[entity]?.events || []).map((e) => {
          const s = new Date(e.start), allDay = !String(e.start).includes("T");
          const day = s.toDateString() === today ? P("Vandaag", "Today") : s.toLocaleDateString(loc, { weekday: "short", day: "numeric", month: "short" });
          return { day, time: allDay ? "" : s.toLocaleTimeString(loc, { hour: "2-digit", minute: "2-digit" }), title: e.summary || "" };
        });
        this._render();
      }).catch(() => {});
    }
    return this.s.cal[entity];
  }
  _thumb(id) {
    if (!id) return "";
    this.s.thumbs ||= {};
    if (this.s.thumbs[id] === undefined) {   // ask once, draw again when it is there
      this.s.thumbs[id] = "";
      this._hass.callWS({ type: "noir_remote/image_thumbs", ids: [id] }).then((r) => { Object.assign(this.s.thumbs, r.thumbs || {}); this._render(); }).catch(() => {});
    }
    return this.s.thumbs[id];
  }
  async _store(blob) {   // an uploaded picture -> its id in Home Assistant
    const data = await new Promise((ok, bad) => { const r = new FileReader(); r.onload = () => ok(r.result); r.onerror = bad; r.readAsDataURL(blob); });
    const r = await this._hass.callWS({ type: "noir_remote/image_upload", data });
    this.s.thumbs ||= {};
    Object.assign(this.s.thumbs, r.thumbs || {});
    return r.id;
  }
  _setPic(target, id) {   // target "bg" or a home tile index
    if (target === "bg") this._lookM().bg = id;
    else {
      const t = target.startsWith("app:") ? this.s.model.tv.apps[Number(target.slice(4))] : this._tiles(true)[Number(target)];
      if (t) { if (id) t.img = id; else delete t.img; }
    }
    this._touch();
    this._render();
  }
  _picRow(target, id, label) {   // a picture row: thumbnail, Upload, remove
    return `<div class="row lights" style="align-items:center">
      <span style="width:64px;height:42px;border-radius:8px;background:${this._thumb(id) ? `url(${this._thumb(id)}) center/cover` : "#1a1c20"};border:1px solid #333"></span>
      <b style="flex:1">${esc(label)}</b>
      <label class="btn"><ha-icon icon="mdi:upload"></ha-icon>${L("Upload")}<input type="file" accept="image/*" data-l="pic" data-f="file" data-i="${target}" hidden></label>
      ${id ? `<button class="btn" data-a="delpic" data-i="${target}"><ha-icon icon="mdi:close"></ha-icon></button>` : ""}</div>`;
  }
  // A prompt for any chatbot (ChatGPT, Gemini, Copilot, ...): your style, every tile by name with the shape it has on
  // this device, the background and the TV sources - so the pictures it makes fit. You upload them per tile.
  _prompt() {
    const lk = this._lookM(), d = this._dev(), g = this._grid(d.w || 240, d.h || 320);
    const u = (d.w || 240) / g.wd, tiles = this._tiles(false), pos = this._place(tiles, g);
    const px = (w, h) => `${Math.round(w * u * 2)} x ${Math.round(h * u * 2)} px`;
    const shape = (w, h) => (w > h * 1.15 ? "landscape" : h > w * 1.15 ? "portrait" : "square") + `, aspect ratio ${Math.round(w)}:${Math.round(h)}, about ${px(w, h)}`;
    const items = [];
    tiles.forEach((t, i) => { if (!SHOWS.includes(t.opens)) items.push(`- "${t.label || t.opens}" (a home-screen tile${t.opens ? ", opens " + t.opens : ""}): ${shape(pos[i].w, pos[i].h)}`); });
    (this.s.model.tv.apps || []).forEach((a) => items.push(`- "${a.name}" (a TV source tile; a simple symbol of that source is fine here): ${shape(g.cw, 76)}`));
    items.push(`- "Background" (the whole screen behind everything): ${shape(g.wd, g.hd)}, very dark so white text stays readable`);
    return [
      `Make a set of ${items.length} images for the touchscreen of my remote control, all in one consistent style: ${lk.prompt || "dark, calm, minimal, cinematic, film noir"}.`,
      "Rules for every image: a dark, calm picture with one clear subject that shows what the tile is for; high contrast; no text, no letters, no numbers, no logos, no watermarks, no borders and no rounded corners (the screen rounds them); keep the bottom fifth fairly plain because the name is printed there.",
      "The images (keep exactly these shapes; give each one separately, ready to download, with the name as its file name):",
      ...items,
    ].join("\n");
  }
  _look() {
    const lk = this._lookM(), tiles = this._tiles(true);
    const pic = (target, id, label) => this._picRow(target, id, label);
    const c1 = `<div class="card"><h3>1 · ${L("Accent colour")}</h3><p>${L("The focus ring, selected buttons and sliders. Empty = the skin's own colour.")}</p>
      <div class="bar"><input type="color" style="width:52px;height:36px;padding:2px" data-l="look" data-i="0" data-f="accent" value="${esc(lk.accent || "#bfc2c9")}">
      <button class="btn" data-a="accent_reset">${L("Skin colour")}</button><span class="muted">${esc(lk.accent || L("the skin's"))}</span></div></div>`;
    const c2 = `<div class="card"><h3>2 · ${L("Pictures from your chatbot")}</h3>
      <p>${L("Describe a style, copy the prompt and paste it in any chatbot that makes pictures (ChatGPT, Gemini, Copilot, …). It lists every tile with the shape it has on this device. Then upload the pictures below.")}</p>
      <label class="field"><span>${L("Style")}</span><input data-l="look" data-i="0" data-f="prompt" value="${esc(lk.prompt || "")}" maxlength="200" placeholder="${L("e.g. dark film noir, gold light, minimal")}" style="width:100%"></label>
      <textarea readonly style="width:100%;height:150px;font:12px monospace;box-sizing:border-box">${esc(this._prompt())}</textarea>
      <div class="bar"><button class="btn primary" data-a="copyprompt"><ha-icon icon="mdi:content-copy"></ha-icon>${L("Copy prompt")}</button>
      ${this.s.lookMsg ? `<span class="${this.s.lookErr ? "dirty" : "ok"}">${esc(this.s.lookMsg)}</span>` : ""}</div></div>`;
    const c3 = `<div class="card"><h3>3 · ${L("Background")}</h3>${pic("bg", lk.bg, L("Background"))}</div>`;
    const c4 = `<div class="card"><h3>4 · ${L("Your tiles")}</h3><p>${L("Per tile on Home: upload your own picture. The name stays on it. TV sources: on the TV tab.")}</p>
      ${tiles.map((t, i) => SHOWS.includes(t.opens) ? "" : pic(String(i), t.img, t.label || L("New tile"))).join("")}
      </div>`;
    return { preview: this._home().preview, hint: L("Press Save – the remote fetches the pictures by itself."), body: c1 + c2 + c3 + c4 };
  }
  // ---- Vacuum: any robot vacuum; settings are select entities of the vacuum, rooms a room number or a script ----
  _vac() {
    const m = this.s.model;
    m.vacuum ||= { entity: "", name: "", mode: "", suction: "", mop: "", rooms: [] };
    m.vacuum.rooms ||= [];
    return m.vacuum;
  }
  _vacRooms(st) {   // rooms the vacuum reports itself (e.g. Dreame: attribute "rooms" per map) -> [{name, seg}]
    let r = st?.attributes?.rooms;
    if (r && !Array.isArray(r) && typeof r === "object") r = Object.values(r).find((x) => Array.isArray(x)) || [];
    return (Array.isArray(r) ? r : []).map((x) => ({ name: String(x?.name ?? ""), seg: Number(x?.id ?? x?.segment_id ?? x?.room_id) }))
      .filter((x) => x.name && Number.isFinite(x.seg));
  }
  _vacSelects(entity) {   // the select entities on the same device as the vacuum, guessed per setting
    const ents = this._hass?.entities || {}, dev = ents[entity]?.device_id;
    const own = dev ? Object.keys(ents).filter((e) => e.startsWith("select.") && ents[e].device_id === dev) : [];
    const find = (re) => own.find((e) => re.test(e)) || "";
    return { mode: find(/cleaning_mode|clean_mode|mop_mode|work_mode/), suction: find(/suction|fan_speed|fan_power/),
             mop: find(/water_volume|mop_pad_humidity|mop_humidity|water_level|water_flow|mop_intensity/) };
  }
  _vacuum() {
    const v = this._vac(), st = this._hass?.states || {}, vs = st[v.entity], at = `data-l="vacuum" data-i="0"`;
    const name = v.name || vs?.attributes?.friendly_name || L("Vacuum");
    const opt = (e) => (e && st[e] ? st[e].state : "");
    const sets = [["Mode", v.mode], ["Suction", v.suction || (vs ? "fan" : "")], ["Mop", v.mop]].filter((x) => x[1]);
    const sw = sets.length ? Math.floor((216 - (sets.length - 1) * 8) / sets.length) : 216;
    const setHtml = sets.map((x, n) => `<span class="nvk" style="left:${n * (sw + 8)}px;top:110px;width:${sw}px;height:50px;flex-direction:column;align-items:flex-start;justify-content:center;padding-left:8px;box-sizing:border-box"><small style="color:#969aa3">${L(x[0])}</small><b style="font-size:12px">${esc(x[1] === "fan" ? vs?.attributes?.fan_speed || "–" : opt(x[1]) || "–")}</b></span>`).join("");
    const rooms = v.rooms.map((r, n) => `<span class="nvk" style="left:${(n % 2) * 112}px;top:${236 + Math.floor(n / 2) * 52}px;width:104px;height:46px;justify-content:center">${esc(r.name)}</span>`).join("");
    const preview = this._phone(`<b class="nvt">${esc(name)}</b><small class="nvs">${esc(vs ? vs.state : L("— choose —"))}</small>`,
      `<span class="nvk" style="left:0;top:50px;width:216px;height:52px;justify-content:center"><b>Start</b></span>${setHtml}
       <span class="nvk" style="left:0;top:168px;width:104px;height:38px;justify-content:center">${L("Dock")}</span>
       <span class="nvk" style="left:112px;top:168px;width:104px;height:38px;justify-content:center">${L("Locate")}</span>${rooms}`);
    const c1 = `<div class="card"><h3>1 · ${L("Your vacuum in Home Assistant")}</h3>${this._sel("entity", v.entity, ["vacuum"], at, L("— choose —"))}
      <p class="note">${L("Any brand: start, pause, back to the dock, locate and the status go through Home Assistant.")}</p></div>`;
    const s = (f, label) => `<label class="field"><span>${L(label)}</span>${this._sel(f, v[f], ["select"], at)}</label>`;
    const c2 = `<div class="card"><h3>2 · ${L("Settings on the remote (optional)")}</h3>
      <p>${L("Select entities of your vacuum – tap on the remote = next option. Start then cleans everything with them.")}</p>
      ${s("mode", "Cleaning mode (vacuum / mop / both)")}${s("suction", "Suction (empty = the vacuum's fan speed)")}${s("mop", "Mop water")}</div>`;
    const known = this._vacRooms(vs), used = new Set(v.rooms.map((r) => r.seg));
    const rows = v.rooms.map((r, i) => `<div class="row lights">
      <input data-l="vrooms" data-i="${i}" data-f="name" value="${esc(r.name)}" maxlength="16" placeholder="${L("Name")}">
      ${r.entity ? this._sel("entity", r.entity, ["script", "scene", "button"], `data-l="vrooms" data-i="${i}"`)
        : `<input data-l="vrooms" data-i="${i}" data-f="seg" type="number" min="0" value="${esc(r.seg ?? "")}" placeholder="${L("Room number")}" title="${L("Room number")}">`}
      <span></span>${this._acts("vrooms", i, v.rooms.length)}</div>`).join("");
    const chips = known.filter((r) => !used.has(r.seg)).map((r) => `<button class="chip" data-a="addvroom" data-v="${esc(r.seg)}" data-n="${esc(r.name)}" ${v.rooms.length >= 8 ? "disabled" : ""}><ha-icon icon="mdi:plus"></ha-icon>${esc(r.name)}</button>`).join("");
    const c3 = `<div class="card"><h3>3 · ${L("Rooms (optional)")}</h3>
      <p>${L("A tile per room cleans only that room. Up to 8.")}</p>${rows}
      ${chips ? `<div class="chips">${chips}</div>` : ""}
      <div class="bar" style="margin-top:8px"><button class="btn" data-a="add" data-l="vrooms" ${v.rooms.length >= 8 ? "disabled" : ""}><ha-icon icon="mdi:plus"></ha-icon>${L("Room by number")}</button>
      <button class="btn" data-a="add" data-l="vrooms_run" ${v.rooms.length >= 8 ? "disabled" : ""}><ha-icon icon="mdi:plus"></ha-icon>${L("Room by script")}</button></div>
      <p class="note">${L("Room number: Dreame, Xiaomi and Roborock – NOIR picks their own action. Any other brand: a script, scene or button per room.")}</p></div>`;
    return { preview, hint: L("Add a tile “Vacuum screen” on Home to open it."), body: c1 + c2 + c3 };
  }
  _home() {
    const m = this.s.model, sel = this.s.sel, d = this._dev(), list = this._tiles(false), g = this._grid(d.w || 240, d.h || 320);
    const hasClock = g.big && list.some((t) => t.opens === "clock");
    const top = hasClock ? 34 : g.big ? 70 : 52;
    let pos = this._place(list, g);
    if (g.big) {   // like the firmware: the rows fit the screen - taller when there is room, shorter (down to 56) when there are many
      const rows = pos.reduce((n, p) => Math.max(n, Math.round((p.y + p.h + 6) / (g.rh + 6))), 0);
      if (rows > 0) { g.rh = Math.max(56, Math.min(Math.round(g.cw * 1.1), Math.floor((g.hd - 36 - top - 6 - (rows - 1) * 6) / rows))); pos = this._place(list, g); }
    }
    const tiles = list.map((t, i) => {
      const p = pos[i];
      // info tiles: what Home Assistant has now (the remote shows the same, with forecast / events / history)
      const es = INFO[t.opens] && this._hass.states[t.entity], at_ = es?.attributes || {};
      const live = !es ? "" : t.opens === "weather" ? `${Math.round(at_.temperature ?? 0)}°`
        : t.opens === "calendar" ? (at_.message || "") : `${es.state}${at_.unit_of_measurement ? " " + at_.unit_of_measurement : ""}`;
      const box = `left:${p.x}px;top:${top + p.y}px;width:${p.w}px;height:${p.h}px`, cls = `nvk big ${sel === i ? "sel" : ""}`;
      if (t.opens === "clock") {   // the time big, the date, the weather
        const now = new Date(), w = this._hass.states[t.entity];
        return `<span class="${cls}" data-a="pick" data-drag="tiles" data-i="${i}" style="${box};align-items:center;justify-content:center;flex-direction:column"><b style="font-size:${Math.min(56, p.h / 2.4)}px;font-weight:300">${String(now.getHours()).padStart(2, "0")}:${String(now.getMinutes()).padStart(2, "0")}</b><small>${esc(now.toLocaleDateString({ nl: "nl-NL", de: "de-DE", fr: "fr-FR", es: "es-ES" }[this.s.model.lang] || "en-GB", { weekday: "long", day: "numeric", month: "long" }))}</small>${w ? `<small class="nvs" style="position:static">${Math.round(w.attributes.temperature ?? 0)}° · ${esc(w.state)}</small>` : ""}</span>`;
      }
      if (t.opens === "ticker") {   // name, value and change per sensor
        const rows = (t.ents || []).slice(0, 6).map((e) => { const z = this._hass.states[e]; return `<div style="display:flex;justify-content:space-between;width:100%;font-size:12px"><span>${esc(z?.attributes?.friendly_name || e)}</span><span>${esc(z ? z.state + (z.attributes.unit_of_measurement ? " " + z.attributes.unit_of_measurement : "") : "—")}</span></div>`; }).join("");
        return `<span class="${cls}" data-a="pick" data-drag="tiles" data-i="${i}" style="${box};flex-direction:column;align-items:stretch;justify-content:flex-start;gap:4px"><small class="nvs" style="position:static">${esc(t.label || L("Prices"))}</small>${rows || `<small class="nvs" style="position:static">${L("Choose up to 6 values")}</small>`}</span>`;
      }
      if (t.opens === "calendar" && (t.size === "large" || t.size === "xlarge")) {   // the week as a list, like the firmware
        const ev = this._events(t.entity);
        const rows = ev.slice(0, 8).map((x) => `<div style="display:flex;gap:10px;width:100%;font-size:12px;border-top:1px solid rgba(255,255,255,.07);padding-top:3px"><span style="width:62px">${esc(x.day)}</span><span style="width:40px">${esc(x.time)}</span><span style="color:#969aa3;overflow:hidden;white-space:nowrap;text-overflow:ellipsis;flex:1">${esc(x.title)}</span></div>`).join("");
        return `<span class="${cls}" data-a="pick" data-drag="tiles" data-i="${i}" style="${box};flex-direction:column;align-items:stretch;justify-content:flex-start;gap:3px;overflow:hidden"><small class="nvs" style="position:static">${esc((t.label || L("Calendar")).toUpperCase())}</small>${rows || `<small class="nvs" style="position:static">${t.entity ? L("No events") : "calendar.…"}</small>`}</span>`;
      }
      if (t.opens === "lamps") {   // the lamps of the Lights tab with their state
        const rows = (this.s.model.lights || []).filter((l) => l.entity).slice(0, 6).map((l) => { const z = this._hass.states[l.entity], on = z?.state === "on", b_ = z?.attributes?.brightness; return `<div style="display:flex;justify-content:space-between;width:100%;font-size:12px"><span>${on ? "●" : "○"} ${esc(l.label || l.entity)}</span><span>${!z ? "—" : !on ? P("uit", "off") : b_ != null ? Math.round(b_ / 2.55) + "%" : P("aan", "on")}</span></div>`; }).join("");
        return `<span class="${cls}" data-a="pick" data-drag="tiles" data-i="${i}" style="${box};flex-direction:column;align-items:stretch;justify-content:flex-start;gap:6px"><small class="nvs" style="position:static">${esc(t.label || L("Lights"))}</small>${rows || `<small class="nvs" style="position:static">${L("Add lamps on the Lights tab")}</small>`}</span>`;
      }
      if (t.opens === "media") {   // title, artist, buttons
        const z = this._hass.states[t.entity], a_ = z?.attributes || {};
        return `<span class="${cls}" data-a="pick" data-drag="tiles" data-i="${i}" style="${box};flex-direction:column;align-items:flex-start;justify-content:flex-start"><small class="nvs" style="position:static">${esc(t.label || L("Now playing"))}</small><b>${esc(a_.media_title || (z ? z.state : "—"))}</b><small>${esc(a_.media_artist || "")}</small><span style="margin-top:auto;display:flex;gap:6px"><ha-icon icon="mdi:skip-previous"></ha-icon><ha-icon icon="${z?.state === "playing" ? "mdi:pause" : "mdi:play"}"></ha-icon><ha-icon icon="mdi:skip-next"></ha-icon></span></span>`;
      }
      if (p.q) return `<span class="${cls}" data-a="pick" data-drag="tiles" data-i="${i}" style="${box};align-items:center;justify-content:center;padding:0" title="${esc(t.label)}"><ha-icon icon="${esc(haIcon(t.icon))}"></ha-icon></span>`;   // a quarter: the icon only
      const art = this._thumb(t.img);
      if (art) return `<span class="nvk big ${sel === i ? "sel" : ""}" data-a="pick" data-drag="tiles" data-i="${i}" style="left:${p.x}px;top:${top + p.y}px;width:${p.w}px;height:${p.h}px;background:#000;justify-content:flex-end;padding:0;overflow:hidden"><i style="position:absolute;left:0;top:0;right:0;bottom:${t.label ? 24 : 0}px;background:url(${art}) center/contain no-repeat"></i><b style="position:relative;background:rgba(0,0,0,.55);width:100%;padding:3px 8px;box-sizing:border-box">${esc(t.label)}</b></span>`;
      return `<span class="nvk big ${sel === i ? "sel" : ""}" data-a="pick" data-drag="tiles" data-i="${i}" style="left:${p.x}px;top:${top + p.y}px;width:${p.w}px;height:${p.h}px"><ha-icon icon="${esc(haIcon(t.icon))}"></ha-icon>${live ? `<b style="font-size:18px">${esc(live)}</b>` : ""}<b>${esc(t.label)}</b></span>`;
    }).join("");
    const head = g.big && list.some((t) => t.opens === "clock") ? ""   // a clock tile: no header at all (like the wall panel)
      : g.big ? `<b class="nvt" style="font-size:44px;font-weight:300">${String(new Date().getHours()).padStart(2, "0")}:${String(new Date().getMinutes()).padStart(2, "0")}</b>`
      : `<b class="nvt">NOIR / SIGNATURE</b><small class="nvs">Home Control</small>`;
    const preview = this._phone(head, tiles, d.primary && d.w === 240 && d.h === 320 ? null : g, g.big);
    const at = (i) => `data-l="tiles" data-i="${i}"`;
    const rows = list.map((t, i) => {
      const ent = t.opens === "toggle" ? `<input list="dl-toggle" ${at(i)} data-f="entity" value="${esc(t.entity)}" placeholder="light.… / switch.…">`
        : t.opens === "run" ? `<input list="dl-run" ${at(i)} data-f="entity" value="${esc(t.entity)}" placeholder="scene.… / script.…">`
        : t.opens === "ticker" ? `<span class="muted">${(t.ents || []).filter(Boolean).length} / 6 ${L("values")}</span>`
        : ["media", "weather", "calendar", "clock", "thermostat"].includes(t.opens) ? this._sel("entity", t.entity, INFO[t.opens], at(i), t.opens === "clock" ? L("(optional)") : L("— choose —"))   // a short list: pick it (a text field hides the others once one is filled in)
        : INFO[t.opens] ? `<input list="dl-${t.opens}" ${at(i)} data-f="entity" value="${esc(t.entity)}" placeholder="${INFO[t.opens][0]}.…${t.opens === "clock" ? " " + L("(optional)") : ""}">`
        : `<span class="muted">—</span>`;
      const size = [["quarter", L("Quarter")], ["half", L("Half")], ["full", L("Full")], ["large", L("Large")], ["xlarge", L("Extra large")]].map(([k, l]) => `<option value="${k}" ${(t.size || "half") === k ? "selected" : ""}>${l}</option>`).join("");
      return `<div class="row home ${sel === i ? "sel" : ""}">${this._icon("icon", t.icon, at(i))}
        <input ${at(i)} data-f="label" value="${esc(t.label)}" maxlength="24" placeholder="${L("Name")}">
        <select ${at(i)} data-f="opens">${OPENS.map(([k, l]) => `<option value="${k}" ${k === t.opens ? "selected" : ""}>${L(l)}</option>`).join("")}</select>
        ${ent}
        <select ${at(i)} data-f="size">${size}</select>
        ${this._acts("tiles", i, list.length)}</div>${t.opens === "ticker" ? `<div class="row" style="flex-wrap:wrap;gap:6px;padding-left:44px">${[0, 1, 2, 3, 4, 5].map((j) => `<input list="dl-ticker" ${at(i)} data-f="ent:${j}" value="${esc((t.ents || [])[j] || "")}" placeholder="sensor.…" style="flex:1 1 30%">`).join("")}</div>` : ""}`;
    }).join("");
    const shared = !d.primary && !m.devices?.[d.name]
      ? `<p class="note">${L("This device shows the same tiles as your first remote. Change something and it gets its own home screen.")}</p>` : "";
    return { preview, hint: `${L("Tap a tile to edit it – drag it onto another to swap them")} · ${g.cols} ${L("columns")}`, body: `<div class="card"><h3>${L("Tiles on your home screen")}</h3>${shared}
      <div class="row home head"><span></span><span>${L("Name")}</span><span>${L("Opens")}</span><span>${L("Entity")}</span><span>${L("Size")}</span><span></span></div>
      ${rows}<button class="btn" data-a="add" data-l="tiles"><ha-icon icon="mdi:plus"></ha-icon>${L("Add tile")}</button></div>` };
  }
  _lights() {
    const m = this.s.model, st = this._hass?.states || {};
    const shown = m.lights.filter((l) => l.entity).map((l, i) => {
      const z = st[l.entity], on = z?.state === "on", b = z?.attributes?.brightness;
      const txt = !z ? "?" : !on ? P("Uit", "Off") : b != null ? `${Math.round(b / 2.55)}%` : P("Aan", "On");
      return `<span class="nvk ${on ? "" : "off"}" style="left:0;top:${40 + i * 46}px;width:216px;height:38px;justify-content:center">${esc(l.label || l.entity)} · ${txt}</span>`;
    }).join("");
    const at = (i) => `data-l="lights" data-i="${i}"`;
    const rows = m.lights.map((l, i) => `<div class="row lights">
      <input ${at(i)} data-f="label" value="${esc(l.label)}" maxlength="24" placeholder="${L("Name")}">
      <input list="dl-toggle" ${at(i)} data-f="entity" value="${esc(l.entity)}" placeholder="light.… / switch.…">
      ${(l.entity || "").startsWith("light.") ? `<label><input type="checkbox" ${at(i)} data-f="dim" ${l.dim !== false ? "checked" : ""}> ${L("Dimmable")}</label>` : `<span class="muted">${L("On/off")}</span>`}
      ${this._acts("lights", i, m.lights.length)}</div>`).join("");
    return { preview: this._phone(`<b class="nvt">${P("Verlichting", "Lights")}</b>`, shown), hint: L("Tap = on/off · hold = dim"), body: `<div class="card"><h3>${L("Lights")}</h3>
      <p>${L("Also used by")} <b>${L("All off")}</b>.</p>
      <div class="row lights head"><span>${L("Name")}</span><span>${L("Entity")}</span><span>${L("Dimmable")}</span><span></span></div>
      ${rows}<button class="btn" data-a="add" data-l="lights"><ha-icon icon="mdi:plus"></ha-icon>${L("Add light")}</button></div>` };
  }
  _scenes() {
    const m = this.s.model;
    const all = [{ label: P("Alles uit", "All off"), icon: "mdi:power" }, ...m.scenes.filter((s) => s.label)];
    const tiles = all.map((s, n) => `<span class="nvk big" style="left:${(n % 2) * 112}px;top:${36 + Math.floor(n / 2) * 64}px;width:104px;height:56px"><ha-icon icon="${esc(haIcon(s.icon))}"></ha-icon><b>${esc(s.label)}</b></span>`).join("");
    const at = (i) => `data-l="scenes" data-i="${i}"`;
    const rows = m.scenes.map((s, i) => `<div class="row scenes">${this._icon("icon", s.icon, at(i))}
      <input ${at(i)} data-f="label" value="${esc(s.label)}" maxlength="24" placeholder="${L("Name")}">
      <input list="dl-run" ${at(i)} data-f="entity" value="${esc(s.entity)}" placeholder="scene.… / script.…">
      ${this._acts("scenes", i, m.scenes.length)}</div>`).join("");
    return { preview: this._phone(`<b class="nvt">${P("Scènes", "Scenes")}</b>`, tiles), hint: "“All off” is always there", body: `<div class="card"><h3>${L("Scenes")}</h3>
      
      <div class="row scenes head"><span></span><span>${L("Name")}</span><span>${L("Scene or script")}</span><span></span></div>
      ${rows}<button class="btn" data-a="add" data-l="scenes"><ha-icon icon="mdi:plus"></ha-icon>${L("Add scene")}</button></div>` };
  }
  _tv() {
    const tv = this.s.model.tv, at = `data-l="tv" data-i="0"`, st = this._hass?.states || {};
    const apps = tv.apps || [];
    // preview: same grid as the remote (2 columns, logo + name)
    const tiles = apps.slice(0, 6).map((a, n) => this._thumb(a.img)   // your own picture: whole above the name, on black (like the remote)
      ? `<span class="nvk big" style="left:${(n % 2) * 112}px;top:${52 + Math.floor(n / 2) * 80}px;width:104px;height:76px;background:#000;justify-content:flex-end;padding:0;overflow:hidden"><i style="position:absolute;left:0;top:0;right:0;bottom:24px;background:url(${this._thumb(a.img)}) center/contain no-repeat"></i><b style="position:relative;font-size:12px;background:rgba(0,0,0,.55);width:100%;padding:3px 8px;box-sizing:border-box">${esc(a.name)}</b></span>`
      : `<span class="nvk big" style="left:${(n % 2) * 112}px;top:${52 + Math.floor(n / 2) * 80}px;width:104px;height:76px;align-items:center;justify-content:flex-end;gap:4px">
      ${a.logo ? `<img src="${LOGO_URL(esc(a.logo))}" width="34" height="34" style="margin-bottom:auto;margin-top:6px">` : ""}<b style="font-size:12px;color:#bfc2c9">${esc(a.name)}</b></span>`).join("")
      || `<small class="nvs" style="top:80px">${L("No sources yet")}</small>`;
    const tvs = st[tv.entity];
    const on = tvs && !["off", "unavailable", "unknown"].includes(tvs.state);
    const preview = this._phone(`<b class="nvt">TV</b><small class="nvs">${on ? "● " + P("Aan", "On") + (tvs.attributes.source ? " · " + esc(tvs.attributes.source) : "") : P("Uit", "Off")}</small>`, tiles);
    // 1 · TV
    const c1 = `<div class="card"><h3>1 · ${L("Your TV in Home Assistant")}</h3>${this._sel("entity", tv.entity, ["media_player"], at)}</div>`;
    // 2 · infrared profile
    const prof = (this.s.profiles || []).map((p) => `<div class="mode ${tv.profile === p.key ? "on" : ""}" data-a="profile" data-v="${esc(p.key)}"><b>${esc(p.name)}</b><span>${esc(p.tested)}</span></div>`).join("")
      + `<div class="mode ${!tv.profile ? "on" : ""}" data-a="profile" data-v=""><b>${L("No infrared")}</b><span>${L("Everything via Home Assistant")}</span></div>`;
    const test = tv.profile ? `<div class="bar" style="margin-top:12px"><b>${L("Test")}:</b>
        <button class="btn" data-a="test" data-k="power_on"><ha-icon icon="mdi:power"></ha-icon>${L("On")}</button>
        <button class="btn" data-a="test" data-k="power_off"><ha-icon icon="mdi:power-off"></ha-icon>${L("Off")}</button>
        <span class="${this.s.testErr ? "dirty" : "ok"}">${esc(this.s.testMsg || "")}</span></div>` : "";
    // NOIR Dock: which way the infrared goes (the dock sends for every NOIR device and for voice)
    const via = tv.ir_via === "dock" ? "dock" : "remote";
    const vcard = (k, t, sub) => `<div class="mode ${via === k ? "on" : ""}" data-a="irvia" data-v="${k}"><b>${L(t)}</b><span>${L(sub)}</span></div>`;
    const dock = this.s.dock && tv.profile ? `<p style="margin-top:12px"><b>${L("Infrared via")}</b></p><div class="modes">
        ${vcard("dock", "Dock only", "The dock sends – the remote need not point at the TV")}
        ${vcard("remote", "Remote only", "Only the remote's own infrared")}</div>
      <p class="note">${L("The wall panel and voice always use the dock.")}</p>` : "";
    const c2 = `<div class="card"><h3>2 · ${L("Switching on and keys")}</h3><div class="modes">${prof}</div>${test}${dock}
      <p class="note">${L("Brand not listed? See docs/tv.md – one small file adds it.")}</p></div>`;
    // 3 · speaker
    const sp = st[tv.speaker], spSrc = sp?.attributes?.source_list || [];
    const srcList = tv.speaker_source && !spSrc.includes(tv.speaker_source) ? [tv.speaker_source, ...spSrc] : spSrc;
    const spSel = tv.speaker ? `<p style="margin-top:10px">${L("Switch it on with")}</p><select ${at} data-f="speaker_source">
        <option value="">${L("On (standard)")}</option>${srcList.map((x) => `<option value="${esc(x)}" ${x === tv.speaker_source ? "selected" : ""}>${L("Source")}: ${esc(x)}</option>`).join("")}</select>
        <p class="note">${L("Speaker does not switch on? Choose the source it plays the TV on – choosing a source wakes it up.")}</p>` : "";
    const c3 = `<div class="card"><h3>3 · ${L("Speaker (optional)")}</h3><p>${L("Switches on with the TV, gets the volume keys.")}</p>${this._sel("speaker", tv.speaker, ["media_player"], at)}${spSel}</div>`;
    // 4 · sources
    const logoSel = (i, val) => {
      const opt = (g) => (this.s.logos || []).filter((x) => x.group === g).map((x) => `<option value="${esc(x.key)}" ${x.key === val ? "selected" : ""}>${esc(x.name)}</option>`).join("");
      return `<span class="ico" style="width:52px;height:40px;background:#15171b;color:#e4e7ec">${val ? `<img src="${LOGO_URL(esc(val))}" width="28" height="28">` : `<ha-icon icon="mdi:image-off-outline"></ha-icon>`}
        <select data-l="apps" data-i="${i}" data-f="logo" title="${L("Logo")}"><option value="">${L("No logo")}</option>
        <optgroup label="${L("Brands")}">${opt("brands")}</optgroup><optgroup label="${L("General")}">${opt("generic")}</optgroup></select></span>`;
    };
    const rows = apps.map((a, i) => `<div class="row apps">${logoSel(i, a.logo)}
      <input data-l="apps" data-i="${i}" data-f="name" value="${esc(a.name)}" maxlength="20" placeholder="${L("Name")}">
      <span class="muted" title="${L("Source")}">${esc(a.source)}</span>${this._acts("apps", i, apps.length)}</div>
      <div style="margin:-4px 0 8px 60px">${this._picRow("app:" + i, a.img, L("Own picture (optional)"))}
      ${(a.extra || []).map((x, j) => `<div class="row lights"><input data-l="aextra" data-i="${i}:${j}" data-f="label" value="${esc(x.label)}" maxlength="16" placeholder="${L("Button name, e.g. PS5 on/off")}">
        ${this._sel("entity", x.entity, ["button", "input_button", "switch", "script", "scene", "automation", "light", "media_player"], `data-l="aextra" data-i="${i}:${j}"`)}
        <button class="btn" data-a="delextra" data-i="${i}:${j}"><ha-icon icon="mdi:close"></ha-icon></button></div>`).join("")}
      ${(a.extra || []).length < 4 ? `<button class="btn" data-a="addextra" data-i="${i}"><ha-icon icon="mdi:plus"></ha-icon>${L("Button for this source")}</button>` : ""}</div>`).join("");
    const used = new Set(apps.map((a) => a.source));
    // Many TVs (LG, Samsung) only report their inputs and apps while they are on: remember the last list we saw.
    const ck = `noir_sources_${tv.entity}`;
    let list = tvs?.attributes?.source_list || [];
    try { if (list.length) localStorage.setItem(ck, JSON.stringify(list)); else list = JSON.parse(localStorage.getItem(ck) || "[]"); } catch (e) { /* storage blocked */ }
    const avail = list.filter((x) => !used.has(x));
    const chips = !tv.entity ? `<p class="note">${L("Choose your TV first – its inputs and apps appear here.")}</p>`
      : `${!list.length ? `<p class="note">${L("Switch your TV on – its inputs and apps then appear here.")}</p>` : ""}<div class="chips">${avail.map((x) => `<button class="chip" data-a="addsrc" data-v="${esc(x)}" ${apps.length >= 8 ? "disabled" : ""}><ha-icon icon="mdi:plus"></ha-icon>${esc(x)}</button>`).join("")}
         <button class="chip" data-a="addsrc" data-v="" ${apps.length >= 8 ? "disabled" : ""}><ha-icon icon="mdi:pencil-plus-outline"></ha-icon>${L("Add by hand")}</button>
         <button class="chip" data-a="srcrefresh" ${this.s.srcBusy ? "disabled" : ""}><ha-icon icon="mdi:refresh"></ha-icon>${L(this.s.srcBusy ? "Refreshing…" : "Refresh sources")}</button></div>
         ${this.s.srcMsg ? `<p class="${this.s.srcErr ? "dirty" : "ok"}">${esc(this.s.srcMsg)}</p>` : ""}`;
    const c4 = `<div class="card"><h3>4 · ${L("Sources on your remote")}</h3><p>${L("Tap one below to add it. Up to 8.")}</p>${rows}${chips}
      <p class="note">${L("Own picture: instead of the logo – upload one (the prompt on the Look tab includes your sources).")}</p><p class="note">${L("Pick a source on the remote: the TV screen goes one level deeper – big logo, the TV's status, on/off, mouse and these buttons. Hold Back for the sources again.")}</p>${this.s.lookMsg ? `<p class="${this.s.lookErr ? "dirty" : "ok"}">${esc(this.s.lookMsg)}</p>` : ""}</div>`;
    const noIr = `<div class="card"><h3>2 · ${L("Switching on and keys")}</h3><p class="note">${L("This device has no infrared – the TV goes through Home Assistant.")}</p></div>`;
    return { preview, hint: "", body: c1 + (this._has("ir") || this.s.dock ? c2 : noIr) + c3 + c4 + this._iptvCard(apps) };
  }
  // ---- 5 · IPTV channel list: your TiviBro favourites (Home Assistant fetches their logos and keeps them); the list
  // itself is saved with your screens (your order, what you removed). iptv.py, tivibro.py
  _iptv() { const tv = this.s.model.tv; tv.iptv ||= { source: "", channels: [] }; tv.iptv.channels ||= []; return tv.iptv; }
  _iptvLogo(id) {   // the logo for the list, asked in one go for all the rows that need one
    if (!id) return "";
    const c = this.s.ilogos ||= {};
    if (c[id] === undefined) {
      c[id] = "";
      (this.s.ilogoWant ||= []).push(id);
      clearTimeout(this.s.ilogoT);
      this.s.ilogoT = setTimeout(() => {
        const ids = this.s.ilogoWant.splice(0);
        this._hass.callWS({ type: "noir_remote/iptv_logos", ids }).then((r) => { Object.assign(c, r.logos || {}); this._render(); }).catch(() => {});
      }, 50);
    }
    return c[id];
  }
  _iptvCard(apps) {
    const ip = this._iptv(), ch = ip.channels;
    const guess = apps.find((a) => /tivibro/i.test(a.source + " " + a.name))?.source || "";
    const src = ip.source || guess;
    const srcSel = `<select data-l="iptvsrc" data-f="source"><option value="">${L("— choose —")}</option>${apps.map((a) =>
      `<option value="${esc(a.source)}" ${a.source === src ? "selected" : ""}>${esc(a.name)}</option>`).join("")}</select>`;
    const rows = ch.map((c, i) => `<div class="row iptv">
        <span class="ico" style="width:40px;height:40px;background:#000;border-radius:8px;overflow:hidden">${c.logo && this._iptvLogo(c.logo) ? `<img src="${this._iptvLogo(c.logo)}" width="40" height="40">` : `<small style="color:#969aa3">${esc(c.name.slice(0, 3))}</small>`}</span>
        <span>${c.num !== undefined ? `<small class="muted">${esc(String(c.num))} · </small>` : ""}${esc(c.name)}${c.fav ? ` <ha-icon icon="mdi:star" style="--mdc-icon-size:14px;color:#c9a227"></ha-icon>` : ""}</span>
        <span class="muted">${esc(c.cat || "")}</span>${this._acts("iptv", i, ch.length)}</div>`).join("");
    const tools = ch.length ? `<div class="bar" style="margin-top:8px">
        <button class="btn" data-a="iptvclear"><ha-icon icon="mdi:delete-outline"></ha-icon>${L("Clear the list")}</button></div>` : "";
    const paired = !!this.s.tb?.paired;
    return `<div class="card"><h3>5 · ${L("IPTV channel list (optional)")}</h3>
      <p>${L("Your TiviBro favourites as tiles with their logos on the remote: tap or OK = the TV jumps there. Your other TiviBro lists are under the button Lists on the remote.")}</p>
      ${this._tivibroPart()}
      ${paired ? `<div class="row lights" style="align-items:center;margin-top:12px"><b>${L("Source with the list")}</b>${srcSel}
        <button class="btn" data-a="tbfavs" ${this.s.tbBusy ? "disabled" : ""}><ha-icon icon="mdi:star"></ha-icon>${L(this.s.tbBusy ? "Reading…" : "Favourites from TiviBro")}</button><span></span></div>` : ""}
      ${this.s.iptvMsg ? `<p class="${this.s.iptvErr ? "dirty" : "ok"}">${esc(this.s.iptvMsg)}</p>` : ""}
      ${ch.length ? `<p class="note">${ch.length} ${L("channels – drag or use the arrows to change the order, × removes one. Favourites from TiviBro again replaces the list.")}</p>` : ""}
      ${rows}${tools}
      <p class="note">${L("The list and logos stay in Home Assistant (not on the internet). The remote only sends the channel number; Home Assistant only accepts channels from this list.")}</p></div>`;
  }
  // TiviBro's own lists (button "Lijsten" on the remote): pair once with the code TiviBro shows (tivibro.py)
  _tivibroPart() {
    const t = this.s.tb;
    if (t === undefined) { this.s.tb = null; this._tivibro("status"); }
    const busy = this.s.tbBusy, msg = this.s.tbMsg ? `<p class="${this.s.tbErr ? "dirty" : "ok"}">${esc(this.s.tbMsg)}</p>` : "";
    if (t?.paired) return `<h4>${L("TiviBro lists")}</h4>
      <p class="ok">${L("Paired with")} ${esc(t.tv || t.host)} · ${t.groups} ${L("lists")} · ${t.channels} ${L("channels")}</p>${msg}
      ${(t.names || []).length ? `<details><summary>${L("The lists")}</summary><ol class="note">${t.names.map((n) => `<li>${esc(n[0])} <span class="muted">(${n[1]})</span></li>`).join("")}</ol></details>` : ""}
      <div class="bar"><button class="btn" data-a="tbrefresh" ${busy ? "disabled" : ""}><ha-icon icon="mdi:refresh"></ha-icon>${L(busy ? "Reading…" : "Read the lists again")}</button>
        <button class="btn" data-a="tbforget" ${busy ? "disabled" : ""}><ha-icon icon="mdi:link-off"></ha-icon>${L("Unpair")}</button></div>
      <p class="note">${L("Lists come from TiviBro as you filtered them there. TiviBro has to be open on the TV to read them; the last lists stay in Home Assistant.")}</p>`;
    return `<h4>${L("TiviBro lists")}</h4>
      <p>${L("On the TV in TiviBro: Settings > Phone app and web editor > switch Phone app connection on, then Pair the TiviBro app. Type the code it shows here.")}</p>
      <div class="row lights" style="align-items:center"><b>${L("TV address")}</b><input type="text" data-l="tbhost" data-f="v" placeholder="192.168.1.20" value="${esc(this.s.tbHost || "")}"><span></span></div>
      <div class="row lights" style="align-items:center"><b>${L("Code")}</b><input type="text" data-l="tbcode" data-f="v" placeholder="XXXX-XXXX-XXXX" autocomplete="off" value="${esc(this.s.tbCode || "")}">
        <button class="btn" data-a="tbpair" ${busy ? "disabled" : ""}><ha-icon icon="mdi:link-variant"></ha-icon>${L(busy ? "Pairing…" : "Pair")}</button></div>${msg}
      <p class="note">${L("The key from pairing stays in Home Assistant only.")}</p>`;
  }
  async _tivibro(op, extra) {
    this.s.tbBusy = op !== "status"; if (op !== "status") { this.s.tbMsg = ""; this._render(); }
    try {
      const r = await this._hass.callWS(Object.assign({ type: "noir_remote/tivibro", op }, extra || {}));
      this.s.tb = r;
      this.s.tbErr = !!r.error;
      this.s.tbMsg = r.error ? L(r.error) : op === "pair" ? L("Paired.") : op === "refresh" ? L("Lists read.") : "";
      if (op === "favs" && !r.error) {   // TiviBro's favourites (with logos) become the channel list: no ZIP needed
        const ip = this._iptv();
        ip.channels = (r.channels || []).slice(0, 300);
        if (!ip.source) ip.source = (this.s.model.tv.apps || []).find((a) => /tivibro/i.test(a.source + " " + a.name))?.source || "";
        this.s.ilogos = {};
        this._touch();
        this.s.tbMsg = "";
        this.s.iptvErr = !ip.channels.length;
        this.s.iptvMsg = ip.channels.length ? `${ip.channels.length} ${L("channels loaded – press Save.")}` : L("No favourites in TiviBro yet");
      }
      if (op === "pair" && !r.error) this.s.tbCode = "";
    } catch (err) { this.s.tbErr = true; this.s.tbMsg = String(err?.message || err); }
    this.s.tbBusy = false;
    this._render();
  }
  _remote() {
    const eco = this.s.model.mode === "eco";
    const card = (k, ic, t, sub) => `<div class="mode ${(k === "eco") === eco ? "on" : ""}" data-a="mode" data-m="${k}"><ha-icon icon="${ic}"></ha-icon><b>${t}</b><span>${sub}</span></div>`;
    const mode = this._has("battery") ? `<div class="card"><h3>${L("Mode")}</h3><div class="modes">
        ${card("full", "mdi:lightning-bolt", "Full", L("Always ready"))}
        ${card("eco", "mdi:leaf", "Eco", L("Longer battery"))}</div></div>` : "";
    return { preview: this._phone(`<b class="nvt">NOIR / SIGNATURE</b><small class="nvs">Home Control</small>`, ""), hint: "", body: `
      ${mode}
      <div class="card"><h3>${L("Language")}</h3><div class="modes">
        ${(this.s.languages?.length ? this.s.languages : [{ code: "nl", name: "Nederlands" }, { code: "en", name: "English" }]).map((x) =>
          `<div class="mode ${LANG === x.code ? "on" : ""}" data-a="lang" data-v="${esc(x.code)}"><b>${esc(x.name)}</b><span>Remote + Builder</span></div>`).join("")}</div></div>
      ${this._updates()}
      <div class="card"><details><summary>${L("First-time setup")}</summary>
        <p><b>1</b> · ${L("Install the firmware from your browser (Chrome or Edge): connect the remote by USB and press Install.")}</p>
        <p><a class="btn primary" href="${INSTALL_URL}" target="_blank" rel="noopener"><ha-icon icon="mdi:usb"></ha-icon>${L("Open the installer")}</a></p>
        <p><b>2</b> · ${L("Connect your phone to the Wi-Fi network “noir-remote setup” and choose your own Wi-Fi.")}</p>
        <p><b>3</b> · ${L("Done: Home Assistant adds the remote by itself – no keys, no files.")}</p></details></div>` };
  }

  _render() {
    if (!this._hass) return;
    this._painted = true;
    const m = this.s.model;
    if (!m) { this.shadowRoot.innerHTML = `<style>${CSS}</style><div class="wrap"><h1>NOIR Builder</h1><p class="sub">${esc(this.s.msg || "Loading…")}</p></div>`; return; }
    LANG = m.lang || "nl";
    const t = { home: this._home, lights: this._lights, scenes: this._scenes, tv: this._tv, audio: this._audio, airco: this._airco, vacuum: this._vacuum, look: this._look, remote: this._remote }[this.s.tab].call(this);
    const y = this.scrollTop;   // the panel scrolls itself (Home Assistant gives it a fixed height)
    this.shadowRoot.innerHTML = `<style>${CSS}</style><div class="wrap">
      <div class="top">${this._narrow ? "<ha-menu-button></ha-menu-button>" : ""}<h1>NOIR Builder</h1></div><p class="sub">${L("What you see left is what your remote shows.")}</p>
      ${this._devBar()}<div class="tabs">${TABS.map(([k, l, ic]) => `<button class="tab ${k === this.s.tab ? "on" : ""}" data-a="tab" data-t="${k}"><ha-icon icon="${ic}"></ha-icon>${L(l)}</button>`).join("")}</div>
      <div class="main"><div class="phone">${t.preview}<small class="hint">${t.hint}</small></div>
        <div class="ed">${t.body}
          <div class="bar"><button class="btn primary" data-a="save" ${this.s.dirty ? "" : "disabled"}><ha-icon icon="mdi:content-save"></ha-icon>${L("Save")}</button>
            ${this.s.dirty ? `<span class="dirty">${L("Unsaved changes")}</span>` : this.s.msg ? `<span class="ok">${esc(this.s.msg)}</span>` : ""}</div></div></div>
      ${this._list("dl-toggle", ["light", "switch", "input_boolean", "fan"])}${this._list("dl-run", ["scene", "script"])}
      ${Object.entries(INFO).map(([k, d]) => this._list("dl-" + k, d)).join("")}</div>`;
    this.scrollTop = y;
    const mb = this.shadowRoot.querySelector("ha-menu-button");   // phone: the sidebar opens from here
    if (mb) { mb.hass = this._hass; mb.narrow = true; }
  }

  _click(e) {
    if (this._dragged) return;
    const b = e.target.closest("[data-a]");
    if (!b) return;
    const a = b.dataset.a, m = this.s.model, l = b.dataset.l, i = Number(b.dataset.i);
    if (a === "tab") { this.s.tab = b.dataset.t; this.s.sel = null; }
    else if (a === "dev") { this.s.dev = b.dataset.v; this.s.sel = null; }
    else if (a === "pick") { this.s.sel = i; }
    else if (a === "mode") { m.mode = b.dataset.m; this._touch(); }
    else if (a === "lang") {   // switch language; standard tile names follow
      // a standard name in any language -> the same name in the new language
      const STD = [["Verlichting", "Lights"], ["Scènes", "Scenes"], ["Alles uit", "All off"], ["Instellingen", "Settings"], ["Airco", "Airco"]];
      const name = (nl, en, lang) => lang === "nl" ? nl : lang === "en" ? en : (PACKS[lang]?.builder?.[en] || en);
      const langs = ["nl", "en", ...Object.keys(PACKS)];
      const to = b.dataset.v;
      for (const t of [m.tiles, ...Object.values(m.devices || {}).map((x) => x.tiles)].flat()) for (const [nl, en] of STD) if (langs.some((lg) => name(nl, en, lg) === t.label)) t.label = name(nl, en, to);
      m.lang = to;
      this._touch();
    }
    else if (a === "profile") { m.tv.profile = b.dataset.v; this.s.testMsg = ""; this._touch(); }
    else if (a === "irvia") { m.tv.ir_via = b.dataset.v; this._touch(); }
    else if (a === "test") { this._test(b.dataset.k); return; }
    else if (a === "addsrc") { this._addSource(b.dataset.v); return; }
    else if (a === "srcrefresh") { this._srcRefresh(); return; }
    else if (a === "tbpair") this._tivibro("pair", { host: this.s.tbHost || "", code: this.s.tbCode || "" });
    else if (a === "tbrefresh") this._tivibro("refresh");
    else if (a === "tbfavs") { if (!this._iptv().channels.length || confirm(L("Replace the channel list with TiviBro's favourites?"))) this._tivibro("favs"); }
    else if (a === "tbforget") { if (!confirm(L("Unpair NOIR from TiviBro?"))) return; this._tivibro("forget"); }
    else if (a === "iptvclear") { if (!confirm(L("Clear the whole channel list?"))) return; this._iptv().channels = []; this._touch(); }
    else if (a === "addasrc") {
      const src = b.dataset.v, au = m.audio;
      if (au.sources.length < 6 && !au.sources.some((x) => x.source === src)) au.sources.push({ name: src.slice(0, 14), source: src });
      this._touch();
    }
    else if (a === "copyprompt") { navigator.clipboard?.writeText(this._prompt()).then(() => { this.s.lookMsg = L("Copied – paste it in your chatbot."); this.s.lookErr = false; this._render(); }); return; }
    else if (a === "delpic") { this._setPic(b.dataset.i, ""); return; }
    else if (a === "addextra") { const ap = m.tv.apps[i]; if (ap) { ap.extra ||= []; if (ap.extra.length < 4) ap.extra.push({ label: "", entity: "" }); } this._touch(); }
    else if (a === "delextra") { const [x, y] = String(b.dataset.i).split(":").map(Number); m.tv.apps[x]?.extra?.splice(y, 1); this._touch(); }
    else if (a === "accent_reset") { this._lookM().accent = ""; this._touch(); }
    else if (a === "addvroom") {
      const r = this._vac().rooms;
      if (r.length < 8) r.push({ name: b.dataset.n.slice(0, 16), seg: Number(b.dataset.v) });
      this._touch();
    }
    else if (a === "channel") { m.channel = b.dataset.v; this._touch(); }
    else if (a === "auto") { m.auto_update = b.dataset.v === "1"; this._touch(); }
    else if (a === "update_all") { this._updateAll(); return; }
    else if (a === "fw_pick") { this._fwPick(b.dataset.d); return; }
    else if (a === "app_pick") { const l = this.s.appHist || []; this._restart(true, this.s.appSel || l[0]?.v || ""); return; }
    else if (a === "app_restart") { this._restart(false); return; }
    else if (a === "save") { this._save(); return; }
    else if (a === "add") {
      if (l === "tiles") { const ts = this._tiles(true); ts.push({ icon: "mdi:lightbulb", label: L("New tile"), opens: "toggle", entity: "", size: "half" }); this.s.sel = ts.length - 1; }
      if (l === "lights") m.lights.push({ label: "", entity: "", dim: true });
      if (l === "scenes") m.scenes.push({ icon: "mdi:play", label: "", entity: "" });
      if (l === "units") m.airco.units.push({ name: "", control: "" });
      if (l === "vrooms" && this._vac().rooms.length < 8) this._vac().rooms.push({ name: "", seg: "" });
      if (l === "vrooms_run" && this._vac().rooms.length < 8) this._vac().rooms.push({ name: "", entity: "script." });
      this._touch();
    } else if (a === "del") { this._list_(l).splice(i, 1); this.s.sel = null; this._touch(); }
    else if (a === "up" || a === "down") {
      const j = a === "up" ? i - 1 : i + 1, arr = this._list_(l);
      if (j < 0 || j >= arr.length) return;
      [arr[i], arr[j]] = [arr[j], arr[i]];
      if (this.s.sel === i) this.s.sel = j;
      this._touch();
    } else return;
    this._render();
  }
  // A new app on the TV: its integration (e.g. LG webOS) only reads the list of inputs and apps when it connects -
  // reload it, so the new app shows up here (the TV must be on)
  async _srcRefresh() {
    const e = this.s.model.tv?.entity;
    if (!e) return;
    const say = (t, err) => { this.s.srcMsg = t; this.s.srcErr = !!err; this._render(); };
    this.s.srcBusy = true;
    say(L("Refreshing…"));
    try {
      await this._hass.callService("homeassistant", "reload_config_entry", { entity_id: e });
      await new Promise((r) => setTimeout(r, 6000));   // it reconnects to the TV
      const n = (this._hass.states[e]?.attributes?.source_list || []).length;
      say(n ? L("Sources refreshed.") : L("Switch your TV on – its inputs and apps then appear here."), !n);
    } catch (err) {
      say(L("Could not refresh the sources") + ": " + (err?.message || err), true);
    }
    this.s.srcBusy = false;
    this._render();
  }
  // The remote's firmware update (ESPHome update entity, e.g. update.noir_remote_firmware)
  _fwEntity(device) {
    // ESPHome's update entity of the remote, found through its device (the entity id can differ: _2, renamed, ...)
    const h = this._hass || {}, st = h.states || {}, ents = h.entities || {}, devs = h.devices || {};
    const norm = (x) => String(x || "").toLowerCase().replace(/[^a-z0-9]/g, "");
    const want = norm(device || this.s.device || "noir-remote");
    const ours = (e) => {
      const r = ents[e];
      if (!r || r.platform !== "esphome") return false;
      const d = devs[r.device_id];
      return d ? [d.name, d.name_by_user].some((n) => norm(n).includes(want)) : norm(e).includes(want);
    };
    return Object.keys(st).find((e) => e.startsWith("update.") && ours(e)) || "";
  }
  // NOIR Remote itself (this integration + the Builder): HACS keeps an update entity for it (platform hacs)
  // NOIR Remote in HACS: what HACS itself shows on its page (installed / available) - the update entity can lag behind
  async _hacs(refresh) {
    try {
      const find = async () => ((await this._hass.callWS({ type: "hacs/repositories/list" })) || [])
        .find((x) => String(x.full_name || "").toLowerCase() === "ronsone/noir_remote");
      let r = await find();
      if (r && refresh) { await this._hass.callWS({ type: "hacs/repository/refresh", repository: String(r.id) }); r = await find(); }
      this.s.hacs = r ? { id: String(r.id), installed: String(r.installed_version || ""), available: String(r.available_version || ""),
                          pending: !!r.pending_upgrade } : null;   // pending_upgrade: HACS's own decision (respects a chosen version)
    } catch (e) { this.s.hacs = this.s.hacs || null; }   // no HACS (or another version): the update entity tells what it knows
    return this.s.hacs;
  }
  // The newest release as the remotes see it: a release carries firmware and app with the same version, and the
  // remotes read the stable firmware straight from GitHub Pages - so they know a new release before HACS does.
  _releaseSeen() {
    const sem = (v) => /^\d+\.\d+\.\d+$/.test(v || "");
    let best = "";
    for (const d of this.s.devices || [{ name: this.s.device }]) {
      const fe = this._fwEntity(d.name), a = (fe && this._hass.states[fe]?.attributes) || {};
      for (const v of [a.latest_version, fe ? this._fwNow(fe) : ""]) if (sem(v) && (!best || verCmp(v, best) > 0)) best = v;
    }
    return best;
  }
  _appInfo() {   // {installed, available, update} from HACS, else from its update entity
    const h = this.s.hacs;
    if (h && h.installed) {
      // HACS can lag behind; when the remotes already see a newer release, that release is the update
      const rel = this._releaseSeen(), inst = h.installed.replace(/^v/, "");
      const behind = !h.pending && !!rel && /^\d+\.\d+\.\d+$/.test(inst) && verCmp(rel, inst) > 0;
      this.s.appTarget = behind ? "v" + rel : null;
      return { installed: h.installed, available: behind ? "v" + rel : h.available, update: h.pending || behind };
    }
    const ae = this._appEntity(), as = ae && this._hass.states[ae], aa = as?.attributes || {};
    return as ? { installed: aa.installed_version || "?", available: aa.latest_version || "", update: as.state === "on" } : null;
  }
  _appEntity() {
    // HACS names it after the repository ("NOIR Remote"); the remote's own firmware update is ESPHome's - skip that one
    const h = this._hass || {}, st = h.states || {}, ents = h.entities || {}, fw = this._fwEntity();
    const ours = (e) => {
      const a = st[e].attributes || {}, p = ents[e]?.platform;
      if (e === fw || p === "esphome") return false;
      return p === "hacs" ? /noir.?remote/i.test(e + " " + (a.title || "") + " " + (a.friendly_name || ""))
        : /noir.?remote/i.test(String(a.release_url || "")) || /^noir.?remote$/i.test(String(a.title || a.friendly_name || "").trim());
    };
    return Object.keys(st).find((e) => e.startsWith("update.") && ours(e)) || "";
  }
  // One card, one button: check both, then update what needs it - the remote's firmware (it downloads and restarts by
  // itself) and NOIR Remote in Home Assistant (HACS, then a restart and this page reloads). Nothing new = nothing happens.
  _updates() {
    const app = this._appInfo();
    const devs = this._fwDevs();
    const fwLines = devs.map((d) => this._fwLine(d)).join("");
    const appLine = !app ? L("Not installed through HACS – update it the way you installed it.")
      : app.update ? `${L("New version")}: <b>${esc(app.available)}</b> (${L("now")} ${esc(app.installed)})`
      : `${L("Up to date")} · ${esc(app.installed)}`;
    const ch = this.s.model.channel === "test" ? "test" : "stable";
    const busy = !!this.s.appBusy || devs.some((d) => this._fwBusy(this._fwEntity(d.name)));
    return `<div class="card"><h3>${L("Updates")}</h3>${fwLines}
      <p><ha-icon icon="mdi:home-assistant" style="--mdc-icon-size:18px"></ha-icon> <b>${L("NOIR app in Home Assistant")}</b> · ${appLine}</p>${app ? this._appList(busy, app.installed) : ""}
      <div class="bar"><button class="btn primary" data-a="update_all" ${busy ? "disabled" : ""}><ha-icon icon="mdi:update"></ha-icon>${L("Update")}</button>
      <button class="btn" data-a="app_restart" ${busy ? "disabled" : ""}><ha-icon icon="mdi:restart"></ha-icon>${L("Restart Home Assistant")}</button>
      ${this.s.appMsg ? `<span class="${this.s.appErr ? "dirty" : "ok"}">${esc(this.s.appMsg)}</span>` : ""}</div>
      <p class="note">${L("Update checks both and only does what is needed. Home Assistant only restarts when NOIR Remote itself got a new version.")}</p>
      <div class="modes" style="margin-top:12px">
      <div class="mode ${ch === "stable" ? "on" : ""}" data-a="channel" data-v="stable"><ha-icon icon="mdi:shield-check-outline"></ha-icon><b>${L("Stable")}</b><span>${L("Released versions")}</span></div>
      <div class="mode ${ch === "test" ? "on" : ""}" data-a="channel" data-v="test"><ha-icon icon="mdi:flask-outline"></ha-icon><b>${L("Test channel")}</b><span>${L("Newest build – for testers")}</span></div></div>
      <div class="modes" style="margin-top:12px">
      <div class="mode ${this.s.model.auto_update ? "" : "on"}" data-a="auto" data-v="0"><ha-icon icon="mdi:gesture-tap-button"></ha-icon><b>${L("By hand")}</b><span>${L("You press Update")}</span></div>
      <div class="mode ${this.s.model.auto_update ? "on" : ""}" data-a="auto" data-v="1"><ha-icon icon="mdi:autorenew"></ha-icon><b>${L("By itself")}</b><span>${L("Each new build right away")}</span></div></div>
      <p class="note">${L("By itself: a new build installs itself within 10 minutes – first the app (Home Assistant restarts, about a minute), then the wall panel, the dock and a remote that is awake.")} ${L("Press Save after changing the channel.")}</p></div>`;
  }
  // The NOIR devices plus the NOIR Dock (its firmware update is ESPHome's too; the dock has no screens)
  _fwDevs() {
    const devs = this.s.devices?.length ? this.s.devices : [{ name: this.s.device, caps: ["battery"] }];
    return this.s.dockName ? [...devs, { name: this.s.dockName, caps: [], dock: true }] : devs;
  }
  _fwBusy(fe) {
    const fa = (fe && this._hass.states[fe]?.attributes) || {};
    return fa.in_progress === true || typeof fa.update_percentage === "number" || typeof fa.in_progress === "number";
  }
  _fwNow(fe) {   // what the device runs: its device info (sent on every connection) beats the update entity
    const fa = (fe && this._hass.states[fe]?.attributes) || {};
    const dev = this._hass.devices?.[this._hass.entities?.[fe]?.device_id];
    return String(dev?.sw_version || "").split(" (")[0] || fa.installed_version || "?";
  }
  _fwLine(d) {
    const fe = this._fwEntity(d.name), fs = fe && this._hass.states[fe], fa = fs?.attributes || {};
    const fwNow = this._fwNow(fe);
    const pct = typeof fa.update_percentage === "number" ? fa.update_percentage : (typeof fa.in_progress === "number" ? fa.in_progress : null);
    const line = !fs ? (d.primary ? `${L("No update found on your remote yet. Remotes with firmware 0.2 install the new firmware once via the installer (USB); after that, updates come here with one button.")}
        <a href="${INSTALL_URL}" target="_blank" rel="noopener">${L("Open the installer")}</a>` : L("not checked yet"))
      : this._fwBusy(fe) ? `${L("Updating…")}${pct != null ? " " + pct + "%" : ""} – ${L("keep the remote close to your Wi-Fi.")}`
      : fs.state === "on" && fa.latest_version !== fwNow ? `${L("New version")}: <b>${esc(fa.latest_version || "")}</b> (${L("now")} ${esc(fwNow)})`
      : `${fa.latest_version ? L("Up to date") : L("not checked yet")} · ${esc(fwNow)}`;
    const icon = d.dock ? "mdi:access-point" : (d.caps || []).includes("battery") ? "mdi:remote" : "mdi:tablet";
    const name = d.dock ? L("NOIR Dock") : (this.s.devices || []).length > 1 ? esc(d.name) : L("Remote");
    // every device its last builds - the dock too (its own folder, firmware/dock/)
    return `<p><ha-icon icon="${icon}" style="--mdc-icon-size:18px"></ha-icon> <b>${name}</b> · ${line}</p>${fs ? this._fwList(d.name, fwNow) : ""}`;
  }
  // The last 5 builds for this device (the workflow keeps them): pick one - also an older one - and install it
  _fwList(dev, fwNow) {
    const all = (this.s.fwHist = this.s.fwHist || {});
    if (!(dev in all)) {
      all[dev] = null;
      this._hass.callWS({ type: "noir_remote/firmwares", device: dev })
        .then((r) => { all[dev] = r?.list || []; this._render(); }).catch(() => { all[dev] = []; });
    }
    const list = all[dev] || [];
    if (!list.length) return "";
    const sel = (this.s.fwSel || {})[dev] || list[0].v;
    const busy = !!this.s.appBusy || this._fwBusy(this._fwEntity(dev));
    const opt = (x) => `<option value="${esc(x.v)}" ${x.v === sel ? "selected" : ""}>${esc(x.v)} · ${L(x.ch === "stable" ? "Stable" : "Test channel")}${x.date ? " · " + esc(x.date.slice(0, 10)) : ""}${x.v === fwNow ? " · " + L("installed") : ""}</option>`;
    return `<div class="bar" style="margin:-4px 0 10px 26px"><span class="note" style="margin:0">${L("Last builds")}:</span>
      <select data-fwsel="${esc(dev)}">${list.map(opt).join("")}</select>
      <button class="btn" data-a="fw_pick" data-d="${esc(dev)}" ${busy ? "disabled" : ""}><ha-icon icon="mdi:download"></ha-icon>${L("Install this version")}</button></div>`;
  }
  // The last 5 releases of the app: pick one - also an older one - HACS installs it, then Home Assistant restarts
  _appList(busy, installed) {
    if (this.s.appHist === undefined) {
      this.s.appHist = null;
      // from GitHub (Home Assistant asks it), else from HACS itself (its own list of releases)
      const fromHacs = async () => {
        if (!this.s.hacs?.id) return [];
        const r = await this._hass.callWS({ type: "hacs/repository/releases", repository_id: this.s.hacs.id });
        return (Array.isArray(r) ? r : r?.releases || []).map((x) => ({ v: String(x.tag || x.tag_name || x.name || ""), ch: x.prerelease ? "test" : "stable",
          date: String(x.published_at || x.published || "") })).filter((x) => x.v).slice(0, 5);
      };
      this._hass.callWS({ type: "noir_remote/app_versions" }).then((r) => r?.list || []).catch(() => [])
        .then(async (l) => (l.length ? l : await fromHacs().catch((e) => { console.warn("NOIR: no app versions from HACS", e); return []; })))
        .then((l) => { this.s.appHist = l; this._render(); });
    }
    const list = this.s.appHist || [];
    if (!list.length) return this.s.appHist ? `<p class="note" style="margin:-4px 0 10px 26px">${L("No app versions found – see the Home Assistant log (NOIR app versions).")}</p>` : "";
    const now = String(installed || "");
    const sel = this.s.appSel || list[0].v;
    const opt = (x) => `<option value="${esc(x.v)}" ${x.v === sel ? "selected" : ""}>${esc(x.v)} · ${L(x.ch === "stable" ? "Stable" : "Test channel")}${x.date ? " · " + esc(x.date.slice(0, 10)) : ""}${x.v === now ? " · " + L("installed") : ""}</option>`;
    return `<div class="bar" style="margin:-4px 0 10px 26px"><span class="note" style="margin:0">${L("Last builds")}:</span>
      <select data-appsel="1">${list.map(opt).join("")}</select>
      <button class="btn" data-a="app_pick" ${busy ? "disabled" : ""}><ha-icon icon="mdi:download"></ha-icon>${L("Install this version")}</button></div>`;
  }
  async _fwPick(dev) {
    const say = (t, err) => { this.s.appMsg = t; this.s.appErr = !!err; this._render(); };
    const list = (this.s.fwHist || {})[dev] || [];
    const target = (this.s.fwSel || {})[dev] || list[0]?.v || "";
    const fe = this._fwEntity(dev), st = () => fe && this._hass.states[fe];
    if (!target || !fe) return;
    if (this._fwNow(fe) === target) { say(`${dev}: ${L("Up to date")} · ${target}`); return; }
    if (!window.confirm(`${dev}: ${L("Install firmware")} ${target}?`)) return;
    this.s.appBusy = true;
    const back = () => this._hass.callWS({ type: "noir_remote/firmware_source", device: dev, version: "" }).catch(() => {});   // its own channel again
    let unmute = async () => {};
    try {
      say(`${dev}: ${L("Checking…")}`);
      unmute = await this._quiet(fe);   // before the manifest too: with voice on even that request failed
      await this._hass.callWS({ type: "noir_remote/firmware_source", device: dev, version: target });
      let until = Date.now() + 30000;   // the device fetches that build's manifest: its update entity then offers it
      while (st()?.attributes?.latest_version !== target) {
        if (Date.now() > until) throw new Error(L("The device did not see this version – is it online?"));
        await this._hass.callService("homeassistant", "update_entity", { entity_id: fe }).catch(() => {});
        await new Promise((r) => setTimeout(r, 3000));
      }
      await this._hass.callService("update", "install", { entity_id: fe });
      until = Date.now() + 6 * 60000;
      while (!(st() && st().state !== "unavailable" && this._fwNow(fe) === target)) {
        if (Date.now() > until) throw new Error(L("The remote takes long – NOIR Remote itself was not updated yet. Press Update again when the remote is back."));
        const p = st()?.attributes?.update_percentage ?? st()?.attributes?.in_progress;
        say(this._updMsg(this._fwDevs().find((x) => x.name === dev) || { name: dev }, p));
        await new Promise((r) => setTimeout(r, 3000));
      }
      await unmute();
      await back();
      this.s.appBusy = false;
      say(`${dev}: ${L("Installed")} · ${target}`);
    } catch (err) {
      await unmute();
      await back();
      this.s.appBusy = false;
      say(`${dev}: ${err?.message || err}`, true);
    }
  }
  // A device with voice (the wall panel) has a switch Mute: on during its update - the wake word and the assistant use
  // the same fast memory the secure download needs (the wall panel's download failed with them on, worked muted).
  // Returns a function that puts it back as it was.
  async _quiet(fe) {
    const h = this._hass, ents = h.entities || {}, dev = ents[fe]?.device_id;
    const mute = dev && Object.keys(ents).find((e) => e.startsWith("switch.") && ents[e].device_id === dev && /mute/i.test(e));
    if (!mute || h.states[mute]?.state !== "off") return async () => {};
    await h.callService("switch", "turn_on", { entity_id: mute }).catch(() => {});
    await new Promise((r) => setTimeout(r, 1500));
    return async () => { await h.callService("switch", "turn_off", { entity_id: mute }).catch(() => {}); };
  }
  // what the message says while a device updates: the remote's own text, or the device's name
  _updMsg(d, p) {
    const pct = typeof p === "number" ? " " + p + "%" : "";
    const remote = !d.dock && (d.caps || []).includes("battery");
    return remote ? `${L("Updating the remote…")}${pct} – ${L("keep the remote close to your Wi-Fi.")}` : `${d.dock ? L("NOIR Dock") : esc(d.name)}: ${L("Updating…")}${pct}`;
  }
  async _updateAll() {
    const say = (t, err) => { this.s.appMsg = t; this.s.appErr = !!err; this._render(); };
    const st = (e) => e && this._hass.states[e];
    this.s.appBusy = true;
    say(L("Checking…"));
    const devs = this._fwDevs().map((d) => ({ ...d, fe: this._fwEntity(d.name) })).filter((d) => d.fe);
    const ae = this._appEntity();
    // HACS only looks at GitHub now and then: let it look now (as its own "Update information")
    await this._hacs(true);
    // devices with voice muted before the check too: with voice on even the manifest request failed (wall panel)
    const backs = await Promise.all(devs.map((d) => this._quiet(d.fe)));
    const unmuteAll = async () => { await Promise.all(backs.map((f) => f())); };
    // ask everything for its newest version first (each device fetches its manifest itself), then wait for the answers
    await Promise.all([...devs.map((d) => d.fe), ae].filter(Boolean).map((e) => this._hass.callService("homeassistant", "update_entity", { entity_id: e }).catch(() => {})));
    await new Promise((r) => setTimeout(r, 4000));
    const todo = devs.filter((d) => st(d.fe)?.state === "on" && st(d.fe)?.attributes?.latest_version !== this._fwNow(d.fe));
    const app = !!this._appInfo()?.update;
    if (!todo.length && !app) { await unmuteAll(); this.s.appBusy = false; say(L("Everything is up to date.")); return; }
    // the devices one after the other, each until it runs its new firmware: a Home Assistant restart in the middle of a
    // download leaves a device hanging
    for (const d of todo) {
      const target = st(d.fe)?.attributes?.latest_version || "";
      const runs = () => { const s = st(d.fe); return !!target && s && s.state !== "unavailable" && (this._fwNow(d.fe) === target || s.attributes?.installed_version === target); };
      const unmute = unmuteAll;
      try { await this._hass.callService("update", "install", { entity_id: d.fe }); }
      catch (err) { await unmute(); this.s.appBusy = false; say(`${d.name}: ${err?.message || err}`, true); return; }
      const until = Date.now() + 6 * 60000;
      while (!runs()) {
        if (Date.now() > until) {
          await unmute();
          this.s.appBusy = false;
          say(`${d.name}: ${L("The remote takes long – NOIR Remote itself was not updated yet. Press Update again when the remote is back.")}`, true);
          return;
        }
        const p = st(d.fe)?.attributes?.update_percentage ?? st(d.fe)?.attributes?.in_progress;
        say(this._updMsg(d, p));
        await new Promise((r) => setTimeout(r, 3000));
      }
    }
    await unmuteAll();
    say(L("The remote is up to date."));
    if (app || this._appInfo()?.update) { await this._restart(true); return; }
    this.s.appBusy = false;
    this._render();
  }
  // install = true: HACS downloads NOIR Remote first. Then Home Assistant restarts and this page reloads when it is
  // back, so the new Builder opens.
  async _restart(install, version) {
    const target = version || this.s.appTarget;   // a chosen version, or the release the remotes already have
    const say = (t, err) => { this.s.appMsg = t; this.s.appErr = !!err; this._render(); };
    if (!window.confirm(L("Home Assistant restarts: lights, automations and the remote are offline for about a minute. Continue?"))) {
      this.s.appBusy = false; say(""); return;
    }
    this.s.appBusy = true;
    try {
      if (install) {
        say(L("Downloading the update…"));
        const h = this.s.hacs;
        if (h?.id) await this._hass.callWS({ type: "hacs/repository/download", repository: h.id, ...(target ? { version: target } : {}) });   // HACS's own choice, a chosen version or the release the remotes already have
        else await this._hass.callService("update", "install", { entity_id: this._appEntity(), ...(target ? { version: target } : {}) });   // HACS's update entity installs a chosen version too
      }
      const conn = this._hass.connection;
      let down = false;
      conn.addEventListener("disconnected", () => { down = true; });
      conn.addEventListener("ready", () => { if (down) window.location.reload(); });
      setTimeout(() => say(L("Still waiting for Home Assistant… reload this page when it is back."), true), 240000);
      say(L("Home Assistant is restarting – this page reloads by itself."));
      this._hass.callService("homeassistant", "restart", {}).catch(() => {});   // the connection drops: that is the restart
    } catch (err) {
      this.s.appBusy = false;
      say(String(err?.message || err), true);
    }
  }
  _change(e) {
    const t = e.target, l = t.dataset.l, f = t.dataset.f;
    if (t.dataset.appsel) { this.s.appSel = t.value; return; }   // Updates: a version of the app
    if (t.dataset.fwsel) { (this.s.fwSel = this.s.fwSel || {})[t.dataset.fwsel] = t.value; return; }   // Updates: a firmware of the list
    if (!l || !f) return;
    if (l === "tbhost") { this.s.tbHost = t.value.trim(); return; }
    if (l === "tbcode") { this.s.tbCode = t.value.trim(); return; }
    if (l === "iptvsrc") { this._iptv().source = t.value; this._touch(); this._render(); return; }
    if (l === "pic" && t.files?.[0]) {   // an upload: store it in Home Assistant, put it on the tile / background
      const target = t.dataset.i;
      this._store(t.files[0]).then((id) => this._setPic(target, id)).catch((err) => { this.s.lookMsg = String(err?.message || err); this.s.lookErr = true; this._render(); });
      return;
    }
    if (l === "aextra") {   // a button of a TV source: "source:button"
      const [x, y] = String(t.dataset.i).split(":").map(Number), it = this.s.model.tv.apps[x]?.extra?.[y];
      if (it) { it[f] = f === "label" ? String(t.value).slice(0, 16) : String(t.value); this._touch(); }
      return;
    }
    if (l === "look") { this._lookM()[f] = String(t.value).trim(); this._touch(); this._render(); return; }
    const m = this.s.model, i = Number(t.dataset.i);
    const v = t.type === "checkbox" ? t.checked : String(t.value).trim();
    const st = this._hass?.states || {};
    if (l === "tv") m.tv[f] = v;
    else if (l === "audio") m.audio[f] = v;
    else if (l === "vacuum") {
      const vac = this._vac();
      vac[f] = v;
      if (f === "entity" && v) {   // a new vacuum: its name and its settings, when they are empty
        if (!vac.name) vac.name = (st[v]?.attributes?.friendly_name || "").slice(0, 24);
        const g = this._vacSelects(v);
        for (const k of ["mode", "suction", "mop"]) if (!vac[k]) vac[k] = g[k];
      }
    }
    else if (l === "vrooms") {
      const r = this._vac().rooms[i];
      if (!r) return;
      if (f === "seg") r.seg = v === "" ? "" : Number(v);
      else r[f] = f === "name" ? v.slice(0, 16) : v;
    }
    else if (l === "smart") { const sm = m.smart || (m.smart = {}); sm[f] = t.type === "checkbox" ? t.checked : t.type === "number" ? Number(v) : v; }
    else if (l === "units") { const it = m.airco.units[i]; if (!it) return; it[f] = f === "name" ? v.slice(0, 16) : v; }
    else if (l === "asrc") { const it = m.audio.sources[i]; if (!it) return; it[f] = v.slice(0, 14) || it.source; }
    else if (l === "apps") {
      const it = m.tv.apps[i];
      if (!it) return;
      it[f] = f === "name" ? v.slice(0, 20) : v;
      if (f === "name" && !it.source) it.source = v;
    } else {
      const it = this._list_(l)[i];
      if (!it) return;
      if (f.startsWith("ent:")) {   // a value of a ticker tile
        const j = Number(f.slice(4));
        it.ents ||= [];
        it.ents[j] = v;
        it.ents = it.ents.map((x) => x || "").slice(0, 6);
        this._touch();
        return;
      }
      if (f === "opens") {
        const was = it.opens;
        it.opens = v;
        if (OPENS_LABEL[was] && it.label === L(OPENS_LABEL[was])) it.label = "";   // a standard name follows the choice
        if (!["toggle", "run"].includes(v)) {
          if (!INFO[v]) it.entity = "";
          else if (it.entity && !INFO[v].includes(it.entity.split(".")[0])) it.entity = "";
          it.icon = OPENS_ICON[v] || it.icon;
          if (!it.label || it.label === L("New tile")) it.label = L(OPENS_LABEL[v] || it.label);
          if (["calendar", "clock", "ticker", "media", "lamps", "thermostat"].includes(v) && (it.size || "half") === "half") it.size = "large";   // these need room
        }
      } else if (f === "entity") {
        it.entity = v;
        if (!it.label && st[v]) it.label = (st[v].attributes.friendly_name || "").slice(0, 24);
      } else it[f] = f === "label" ? v.slice(0, 24) : v;
    }
    this._touch();
    this._render();
  }
}
if (!customElements.get("noir-builder")) customElements.define("noir-builder", NoirBuilder);
