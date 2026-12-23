# reTerminal E1002: Kalender, Wetter und SRF-News auf E-Paper

Eigene Firmware für das **Seeed reTerminal E1002** (ESP32-S3, 7,3" E Ink Spectra 6, 800 × 480, sechs Farben).
Das Display holt sich alles selbst übers WLAN, zeichnet es neu und schläft bis zur nächsten halben Stunde.

<p align="center"><img src="docs/img/dashboard.png" width="800" alt="Dashboard aus abgerundeten Kacheln auf Schwarz: Datum, Wetter jetzt, 24 Stunden, Termine, 4 Tage, SRF-Meldung, Benzinpreis und unten, wer zuhause ist"></p>
<p align="center"><sub>Gerendert vom selben Code wie auf dem Gerät, mit Demo-Daten. Das Foto ist ein Kodak-Testbild.</sub></p>

- **Alles auf einen Blick:** Termine mit dem Wetter zur Startzeit, Wetter für 24 Stunden und 4 Tage, bei jedem
  Refresh eine neue SRF-Top-Meldung, Benzinpreis mit «Lohnt sich die Fahrt?» und Raumklima.
- **[Wer ist zuhause](#wer-ist-zuhause):** auf einen Blick, aus der Anwesenheitserkennung von Home Assistant.
- **[SRF oder NASA](#srf-oder-nasa):** Die linke Taste wechselt zwischen SRF-Meldung und Astronomiebild des Tages.
- **[Lüft-Coach](#lüft-coach):** sagt, wann Lüften gegen Feuchte oder Hitze hilft, mit Bauphysik statt Faustregel.
- **[Updates über das Netz](#updates-über-das-netz):** Ende zu Ende verschlüsselt, signiert, mit automatischem Rückfall.
- **[Fotos in sechs Farben](#fotos-in-sechs-farben):** gemessenes Rasterverfahren, dazu epdoptimize zum Vergleich.
- **Wochenlang ohne Kabel:** pro halbe Stunde rund 15 s wach und dazwischen zweimal ein paar Sekunden, sonst schläft
  der Chip, auch während das Panel sein Bild aufbaut.
- **Auf dem Mac prüfbar:** Vorschau und Tests laufen mit dem Code der Firmware.

## Der Bildschirm

<img src="docs/img/aufbau.png" width="800" alt="Aufbau des Bildschirms mit nummerierten Bereichen">

| | Kachel | Quelle |
|---|---|---|
| 1 | Datum mit Kalenderwoche | NTP, Europe/Zurich |
| 2 | Wetter jetzt, heute Max, Min, Regenrisiko und Wind | [Open-Meteo](https://open-meteo.com) (MeteoSwiss ICON-CH), ohne API-Key |
| 3 | 24 Stunden: Temperatur, Regen, Nacht minutengenau schattiert | Open-Meteo |
| 4 | Termine, rechts das Wetter zur Startzeit | privater iCal-Link (Google Kalender) |
| 5 | Die nächsten 4 Tage | Open-Meteo |
| 6 | SRF-Meldung mit Foto, Dachzeile, Titel und Lead, oder das NASA-Bild des Tages | SRF-RSS «Schweiz» und Startseite, [NASA APOD](https://science.nasa.gov/apod/) |
| 7 | Benzin bei Villoel und im Schweizer Schnitt, grün wenn sich die Fahrt lohnt | [Villoel](https://www.villoel.ch/preise/), [TCS](https://www.tcs.ch/de/camping-reisen/reiseinformationen/wissenswertes/fahrkosten-gebuehren/benzinpreise-schweiz.php) |
| 8 | Raumklima, wer zuhause ist, Hinweise, Akku, Zeitpunkt | SHT40, Home Assistant, Akkuspannung |

Abgerundete Kacheln auf Schwarz, ohne Titel. Farbe trägt Bedeutung: Rot für «heute» und was Aufmerksamkeit braucht,
Grün oder Rot beim Benzin.

**Tasten:** Rechts oder Mitte zeigt die nächste Meldung. Links wechselt zwischen SRF und dem NASA-Bild des Tages.
Rechts blendet zudem den Lüft-Coach aus.
**5 Sekunden halten** löscht das Bild und pausiert bis zum nächsten Tastendruck, etwa für die Ferien.

<details>
<summary><b>Termine und Meldung: wie das Layout Platz verteilt</b></summary>

- Heute und morgen erscheinen immer ausführlich: ganztägige Termine als gelbe Chips, dann Zeit, Titel und Ort.
  Ein laufender Termin hat einen roten Punkt und seine Endzeit («● –13:00»).
- Spätere Tage erscheinen nur, wenn der ganze Tag Platz hat. So wird nichts abgeschnitten, und es braucht kein
  «+ 3 weitere».
- Das Wetter am Termin steht da, wenn Titel und Ort daneben ganz Platz haben, sonst nur bei Regen oder Schnee.
  Wird es eng, wird zuerst der Ort gekürzt, dann der Titel.
- Die Kachel mit den 4 Tagen ist genau so breit wie ihr Inhalt; den Rest bekommen die Termine.
- Titel und Lead der Meldung erscheinen so gross, wie sie ganz Platz haben. Dafür wird zuerst das Foto flacher
  (140 bis 100 px), erst dann die Schrift kleiner.
- Bei starkem Frost («-24°») werden Temperaturen kleiner gesetzt, damit nichts überlappt.
</details>

<details>
<summary><b>Welche SRF-Meldung erscheint?</b></summary>

Beide Feeds sind redaktionell sortiert. Die Firmware führt sie per **Reciprocal Rank Fusion** zu einer Rangliste
zusammen: Was in beiden weit oben steht, kommt zuerst. Es zählen nur Artikel der letzten 36 Stunden ohne Quiz,
davon die besten 24.

- **Wenn ihr meistens hinschaut** (6:30–8:30, 11:30–13:00, 16:00–23:00, einstellbar) oder nach einem Tastendruck:
  die wichtigste noch nicht gezeigte Meldung der Top 16. Sind alle gezeigt, lieber eine Top-8-Meldung wiederholen
  als eine schwache zeigen.
- **Dazwischen:** Meldungen ab Rang 9, damit die wichtigen nicht ungesehen verpuffen.

`host/build/preview day host/demo` spielt einen ganzen Tag durch und zeigt, welche Meldung wann erscheint.

Das Gerät lädt das Foto vor den Benzinpreisen. Aus der Bild-ID des Feeds holt es ein JPEG mit 480 Pixeln
Breite. Scheitert der Abruf oder das Dekodieren, versucht es die 320-Pixel-Variante derselben Aufnahme.
Pro Quelle (SRF und NASA) bleibt das letzte lesbare Bild zusammen mit seiner URL im Flash. Nur wenn die
URL zur Meldung passt, erscheint das gespeicherte Foto. Sonst bleibt bei einem Ausfall der Text lesbar.
</details>

<details>
<summary><b>Lohnt sich die Fahrt zu Villoel?</b></summary>

Hin und zurück sind es 13 km, bei 11,37 l/100 km also 1,48 l Benzin. Bei 1.75 Fr./l kostet die Fahrt 2.59 Fr.
Ist Villoel 8 Rp./l günstiger als der Schweizer Schnitt, ist die Fahrt ab 2.59 / 0.08 ≈ 33 l bezahlt.

Die Firmware rechnet das bei jedem Refresh mit den aktuellen Preisen. Reicht eine übliche Tankfüllung von 50 l,
ist die Kachel grün («Hinfahren lohnt ab 33 l»), sonst rot («lohnt erst ab 130 l» oder «lohnt nicht»). Strecke,
Verbrauch und Tankmenge stehen in `config.h`. Die nächste Tankstelle veröffentlicht keine Preise, deshalb dient
der Schweizer Schnitt des TCS als Vergleich.
</details>

## SRF oder NASA

<img src="docs/img/apod.png" width="600" alt="Links die SRF-Kachel, rechts nach einem Druck auf die linke Taste das Astronomiebild des Tages von NASA mit Datum, Bildnachweis, Titel und Erklärung">

Ein Druck auf die linke Taste, und statt der SRF-Meldung erscheint das **Astronomy Picture of the Day** von NASA. Das
Bild wird ganz gezeigt, auf Schwarz eingepasst, mit Datum, Bildnachweis, Titel und Erklärung (englisch). Ein weiterer
Druck bringt die SRF-Meldung zurück. Die Wahl steht im NVS und übersteht Stromausfall und Updates.

<details>
<summary><b>Sparsam geladen</b></summary>

- **Feed:** Der [Feed](https://science.nasa.gov/feed/apod-basic/) enthält 30 Tage und ist rund 400 KB gross. Das
  Gerät liest nur bis zum ersten `</item>`, etwa 13 KB, und legt dann auf.
- **Nur wenn fällig:** Ein neues Bild erscheint täglich um 05:05 UTC. Vorher bleibt das Gerät beim Feed-Eintrag
  im Flash-Cache und lädt gar nichts.
- **Bild in passender Grösse:** Der Feed verweist auf das Original (`/content/dam/…`, mehrere MB). Die Firmware holt
  dieselbe Datei über NASAs Bildserver (`/dynamicimage/assets/…?w=544&h=420&fit=clip`), so kommen rund 30 KB JPEG. Das Bild wird einmal geladen und danach aus dem Flash-Cache genommen.
- **PNG und Video:** Einzelne Tage sind PNG, auch das dekodiert die Firmware. An einem Videotag ohne Bild
  erscheint nur der Text.
- **Kein Verbrauch an SRF-Meldungen:** Solange das NASA-Bild angezeigt wird, verbraucht die Firmware keine
  SRF-Meldungen. Zurück bei SRF kommt die wichtigste noch nicht gezeigte.
</details>

## Wer ist zuhause

Unten steht für jede Person eine Kachel: **grün mit farbigem Kopf** heisst zuhause, **nur Umriss ohne Farbe** heisst
weg, mit **«?»** ist es unbekannt, etwa während Home Assistant startet. Namen und Frisur (kurz oder lang) stehen in
`secrets.h`. Ohne `HOME_PEOPLE` bleibt der Platz leer.

Zwischen zwei Aktualisierungen wacht das Gerät tagsüber alle 10 Minuten kurz auf (`HOME_CHECK_MINUTES`). Es zeichnet
nur neu, wenn jemand gekommen oder gegangen ist, und behält dabei die SRF-Meldung und die Daten der letzten
Aktualisierung (höchstens 30 Minuten alt). Ein Tastendruck aktualisiert sofort.

Ist niemand zuhause, zeichnet es nur alle 2 Stunden neu (`EMPTY_REFRESH_HOURS`), schaut aber weiter alle 10 Minuten
nach und zeigt dem Ersten, der heimkommt, wieder ein aktuelles Bild.

**Party:** Kommt die letzte Person nach Hause, feiert das ganze Display mit Girlande, Konfetti und Kronen, bis zur nächsten
vollen Aktualisierung (höchstens eine halbe Stunde, kurz vor 23 Uhr bis Mitternacht) oder bis zu einem Tastendruck.

**Bonuslevel:** Ist dann auch noch ein bestimmter Gast da, steht er mit Clownhut in der Mitte. Er kann auch später dazukommen.
In der Statuszeile erscheint er nicht.

<details>
<summary><b>Einrichtung mit Home Assistant</b></summary>

Das Gerät fragt nicht Home Assistant, sondern den Pfad `/presence` auf dem [Update-Server](#updates-über-das-netz). nginx
liest dort genau einen Sensor. So liegt kein Home-Assistant-Token im Gerät, und Cloudflare sieht nur Buchstaben, keine Namen.

1. **Sensor** in `configuration.yaml`, ein Buchstabe pro Person in der Reihenfolge von `HOME_PEOPLE`. Als Quelle
   eignen sich Tracker eines Routers, z. B. aus der UniFi-Integration:
   ```yaml
   template:
     - sensor:
         - name: "Eingang"
           unique_id: eingang
           state: >-
             {% for e in ['device_tracker.anna', 'device_tracker.ben'] -%}
             {{ 'h' if states(e) == 'home' else 'a' if states(e) == 'not_home' else '?' }}
             {%- endfor %}
           attributes:  # nur für das Bonuslevel
             gast: "{% set s = states('device_tracker.emil') %}{{ 'h' if s == 'home' else 'a' if s == 'not_home' else '?' }}"
   ```
2. **Token** eines eigenen Benutzers der Gruppe `system-read-only` in `ha_token.conf` neben der `compose.yaml` (`chmod 600`):
   `proxy_set_header Authorization "Bearer …";`. Ohne Home Assistant muss die Datei leer vorhanden sein.
3. **`HOME_PEOPLE`** und für das Bonuslevel `HOME_GUEST` in `secrets.h` eintragen und die Firmware veröffentlichen.

UniFi gilt als «weg», wer 5 Minuten nicht gesehen wurde. iPhones brauchen für das eigene WLAN eine feste private Adresse
(«Fest» oder «Aus»). Bei «Rotierend» wechselt sie alle zwei Wochen, und der Tracker findet das Gerät nicht mehr.
</details>

## Lüft-Coach

<img src="docs/img/lueften.png" width="800" alt="Einblendung «Jetzt lüften»: 5 Minuten Fenster weit auf, Balken für das Wasser in der Luft innen und aussen und für die kalte Wandecke, daneben der Verlauf der Raumfeuchte">

Der Sensor misst innen, Open-Meteo liefert aussen. Bringt Lüften jetzt etwas, erscheint gross «Jetzt lüften» mit
Dauer, Begründung und den Zahlen dahinter. Blau steht für Feuchte, Rot für dringend und Grün fürs Abkühlen. Die
rechte Taste blendet die Meldung aus. Danach erinnert drei Stunden lang nur ein kleiner Hinweis in der
Statuszeile.

<img src="docs/img/lueften_varianten.png" width="800" alt="Drei Varianten: feuchte Raumluft in Blau, Hitze in Grün, nach dem Ausblenden der kleine Hinweis «Lüften» in der Statuszeile">

<details>
<summary><b>Die Regeln</b> (nach Verbraucherzentrale, Umweltbundesamt und BFE)</summary>

- **Absolute statt relative Feuchte:** Lüften trocknet nur, wenn draussen weniger Wasser in der Luft ist
  (g/m³). Kalte Winterluft mit 85 % enthält weit weniger Wasser als Raumluft mit 60 %.
- **Die kälteste Wandstelle zählt:** θ<sub>Ecke</sub> = θ<sub>aussen</sub> + f<sub>Rsi</sub> · (θ<sub>innen</sub> −
  θ<sub>aussen</sub>).
  - DIN 4108-2 verlangt heute f<sub>Rsi</sub> ≥ 0,70. Für das Haus von 1970 ist 0,60 eingestellt (`AIR_FRSI`).
  - Ab 80 % Feuchte in der Ecke droht Schimmel. Der Coach meldet sich ab 80 % in der Ecke oder 62 % im Raum,
    dringend ab 85 % bzw. 70 %.
- **Die Wand ist träge:** Für die Ecke zählt das Mittel der Aussentemperatur über 24 Stunden.
- **Stosslüften:** Im Winter rund 5 Minuten, bei Frost oder Wind kürzer, bei milder Luft bis 20 Minuten.
- **Hitze:** Ab 26 °C innen, wenn es draussen mindestens 3° kühler und nicht schwüler ist.
- **Hysterese:** Einmal aktiv, bleibt der Coach an, bis die Ecke unter 76 % bzw. der Raum unter 58 % fällt. Im
  Nachlauf erscheint nur der kleine Hinweis. Jede Empfehlung hält nur sich selbst am Leben.
- **Nur frische Daten:** Der Coach rechnet nie mit Wetter aus dem Cache. Solange er das Dashboard verdeckt, wird
  keine SRF-Meldung verbraucht.

Die Rechnung ist eine Abschätzung. Genauer wird sie, wenn man an einem kalten Tag die kälteste Ecke mit einem
Infrarot-Thermometer misst und f<sub>Rsi</sub> = (θ<sub>Ecke</sub> − θ<sub>aussen</sub>) / (θ<sub>innen</sub> −
θ<sub>aussen</sub>) als `AIR_FRSI` einträgt.
</details>

## Schnellstart

```bash
brew install arduino-cli
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@4.0.0
arduino-cli lib install GxEPD2 ArduinoJson "Sensirion I2C SHT4x"

cp firmware/eink_dashboard/secrets.example.h firmware/eink_dashboard/secrets.h   # WLAN, iCal-Link (git-ignoriert)
tools/flash.sh        # per USB-C bauen und flashen
tools/monitor.sh      # Log ansehen
tools/release.sh      # später: neue Firmware übers Netz verteilen
```

Ort, Feeds, Intervalle und Nachtpause stehen in [`config.h`](firmware/eink_dashboard/config.h).
**Vorschau ohne Gerät:** `tools/preview.sh --demo` schreibt `host/build/preview_look.png`.

## Wie es läuft

<img src="docs/img/ablauf.png" width="720" alt="Zeitlicher Ablauf eines Kaltstarts, gemessen am 28.11.2026: WLAN, Downloads, Zeichnen, 29 s Panel-Refresh">

Das Gerät wacht kurz nach :00 und :30 auf, zwischen 23 und 6 Uhr nur um Mitternacht. Dazwischen schaut es tagsüber
alle 10 Minuten nach, [wer zuhause ist](#wer-ist-zuhause). Ist niemand da, gibt es nur alle 2 Stunden ein neues Bild.

Ein voller Durchgang dauert rund 45 s. Davon entfallen 29 s auf den Refresh des Panels, und in dieser Zeit schläft der
Chip. Das WLAN steht nach 1,6 s, ab dem zweiten Mal ohne Suchlauf. Geschätzt reicht der Akku rund 6 Wochen; gemessen
ist das nicht.

<details>
<summary><b>Robustheit, Displaypflege und Akku im Detail</b></summary>

- **Downloads:** HTTPS mit Zertifikatsprüfung.
  - Die letzte vollständige Antwort liegt im Flash-Cache. Schlägt ein Download fehl, steht «Daten alt» in der
    Statuszeile.
  - Verbindungen brechen nach 15 s ab. Nach 100 s beginnt kein Download mehr, und ein Watchdog schickt das Gerät
    nach 3 Minuten sicher schlafen.
- **Ohne Uhrzeit** (Stromausfall ohne Zeitserver) erscheint ein Hinweis statt eines Dashboards vom 1.1.1970.
- **Benzinpreise** ändern sich selten. Sie werden darum nur alle 6 Stunden (Villoel) bzw. 12 Stunden (TCS) geladen
  und bleiben über den Deep Sleep erhalten.
- **Displaypflege** nach Seeed: mindestens einmal täglich neu zeichnen. Bei 5 % Akku ersetzt «Akku leer» das Bild,
  bevor das Gerät ausgeht. Nach dem Laden startet es von selbst.
- **Stromsparen:** Während der 29 s Refresh schläft der Chip (Light Sleep, geweckt durch BUSY). Anfragen an denselben
  Server teilen sich eine Verbindung. Kommt oder geht jemand, wird nichts neu geladen, was noch frisch ist.
- **Akku-Schätzung:** Mit angenommenen 40 mA für den wachen Chip, 60 mA fürs WLAN und 27 mA fürs Panel braucht ein
  simulierter Tag (37 volle Durchgänge, 70 Blicke auf die Anwesenheit) 27 mAh, ohne das Stromsparen 46. Bei
  angenommenen 1500 mAh nutzbarer Kapazität wären das 8 Wochen. Der Ruhestrom der Platine ist nicht bekannt und fehlt
  darin, deshalb die vorsichtigeren 6 Wochen.
- **Gemessener Kaltstart** vom 28.11.2026 ([vollständiges Log](docs/logs/geraet_aufwachen.log)):

```text
Wi-Fi ok (scan, ch 1, -51 dBm) in 1601 ms
  weather.json: 2586 bytes in 2791 ms
  cal.ics: 81936 bytes in 2216 ms
  news.xml: 35891 bytes in 2735 ms
  news2.xml: 48304 bytes in 2778 ms
  photo.jpg: 18544 bytes in 2671 ms
rendered in 1369 ms
panel refreshed in 29259 ms
sleeping 1741 s
```
</details>

## Updates über das Netz

<img src="docs/img/updates.png" width="800" alt="Ablauf eines Updates: Mac verschlüsselt und signiert, Server und Cloudflare sehen nur Chiffretext, das Gerät prüft und entschlüsselt">

`tools/release.sh` baut die Firmware, verschlüsselt und signiert sie und legt sie per ssh auf einen kleinen
Server. Das Gerät schaut vor jedem neuen Bild nach und installiert eine neuere Version sofort. Weil die Firmware
WLAN-Passwort und Kalender-Link enthält, ist **die Datei selbst** Ende zu Ende geschützt, nicht nur die
Verbindung. Cloudflare beendet TLS nämlich an seinem Rand.

| Schicht | Umsetzung |
|---|---|
| Vertraulichkeit | AES-256-GCM, neuer Nonce pro Release. Der Schlüssel liegt nur auf dem Mac und im Gerät |
| Echtheit | ECDSA P-256 über das Manifest. Der private Schlüssel verlässt den Mac nie |
| Integrität | GCM-Tag, SHA-256 und ESP-Image-Prüfung, bevor der neue App-Slot aktiv wird |
| Kein Downgrade | Nur höhere Versionen mit passendem Board, Partitionslayout und Dateinamen |
| Zugang | Cloudflare Access mit Service Token, sonst 401. nginx lässt Host und [Access-JWT](https://developers.cloudflare.com/cloudflare-one/access-controls/applications/http-apps/authorization-cookie/validating-json/) lokal prüfen (Signatur, Aussteller, App und Gültigkeit) |
| Server | schreibgeschützter Container ohne Rechte, Port nur auf der Docker-Bridge |
| Rückfall | Die neue Version bleibt nur nach einem gültigen Manifest und einem abgeschlossenen Panel-Refresh laut BUSY-Signal |

Die Prüfung kostet höchstens rund 2 s, ein Update 15 bis 20 s. Unter 30 % Akku gibt es kein Update. Ein
Fehlschlag stört das Dashboard nie. Nach drei Fehlversuchen oder einem Rückfall wartet das Gerät auf die nächste
Version; den Rückfall merkt es sich im NVS, das auch einen Absturz-Neustart übersteht. Flash Encryption per eFuse ist bewusst nicht aktiv, weil sie unumkehrbar ist.

<details>
<summary><b>Einrichtung und Alltag</b></summary>

1. **Cloudflare Zero Trust**
   - Im Tunnel einen Public Hostname auf `http://172.17.0.1:8187` anlegen.
   - Ein Service Token erstellen.
   - Für den Hostname eine Self-hosted-Applikation mit der Policy *Service Auth: Service Token* anlegen und
     «Return 401 Response» einschalten.
   - Eine WAF-Regel gegen Skripte (z. B. `curl`, `httpclient`) darf den User-Agent `eink-dashboard/…` nicht treffen.
2. **Server** – Den Ordner `server/` nach `~/docker-compose/reterminal-ota/` auf den Docker-Host mit Python 3
   kopieren. In der dortigen `.env` den Hostnamen `OTA_HOST` ohne Protokoll, den Teamnamen `CF_TEAM` ohne
   `.cloudflareaccess.com` und den AUD-Tag `CF_AUD` der Dashboard-App eintragen. Die App eines anderen
   Projekts auf demselben Host hat ihren eigenen AUD-Tag. Den Geräte-Token braucht der Server nicht.
   `mkdir -p ~/docker-data/reterminal-ota/releases` ausführen und im Compose-Ordner `touch ha_token.conf` (Inhalt siehe
   [Wer ist zuhause](#wer-ist-zuhause)) und
   `docker compose up -d --build` starten. Der Benutzer mit UID 1000 braucht Lesezugriff auf die Releases.
3. **`secrets.h`:** `OTA_URL`, `CF_ACCESS_CLIENT_ID` und `CF_ACCESS_CLIENT_SECRET` eintragen.
4. **Einmal per USB flashen:** `tools/flash.sh`. Der erste Build legt die Schlüssel in `~/.config/reterminal-ota/` an.
   Diesen Ordner gut sichern, ohne ihn gehen Updates nur noch per USB.

**Im Alltag:** `tools/release.sh`. Die Version ist die Bauzeit (`JJMMTTHHMM`), mindestens aber die Version auf
dem Server plus eins. Veröffentlicht wird nur committeter Code; für Tests gibt es `RELEASE_DIRTY=1`. Der Build bricht ab,
wenn die Rückfall-Funktion den Arduino-Core nicht wirklich ersetzt. Das Manifest wird automatisch mit den
vorhandenen Schlüsseln signiert. Der Server sperrt den Ordner während der Veröffentlichung, lehnt ältere oder
widersprüchliche Versionen ab und aktiviert das Manifest erst nach vollständiger Übertragung. Für einen
Rückweg den gewünschten Code mit höherer Versionsnummer veröffentlichen.

**Kontrolle** – Das serielle Log zeigt Zeilen mit `ota:`. In `docker logs reterminal-ota` steht beim
regulären Manifestabruf die laufende Firmwareversion, `pending` oder `running` und der letzte
Anzeigezustand. `running srf-480` bedeutet, dass die Firmware läuft, beim letzten Dashboard ein
480 Pixel breites SRF-Foto dekodiert hat und der Panel-Refresh abgeschlossen wurde. `srf-0` bedeutet
kein Foto. Beim ersten Start steht `boot`. Der Status enthält keine Bildadresse oder Kalenderdaten.

**Schlüssel wechseln:** `.venv/bin/python3 tools/ota_tool.py rotate`, danach `tools/flash.sh` per USB. Über das
Netz geht das bewusst nicht: Ein verratener alter Schlüssel würde den neuen gleich mitverraten.
</details>

## Fotos in sechs Farben

Text, Symbole und Kurven zeichnet die Firmware direkt in den sechs Panelfarben; gerastert werden nur Fotos.
Welches Verfahren am besten aussieht, ist **gemessen** ([`tools/dither_eval.py`](tools/dither_eval.py)):
- 13 SRF-Newsbilder und 25 Kodak-Testbilder
- simuliert mit vier publizierten Messungen echter Spectra-6-Panels
- bewertet mit **S-CIELAB**, einem Farbabstand, der feine Punkte mischt wie das Auge

<img src="docs/img/dithering_messung.png" width="720" alt="Balkendiagramm: gewähltes Verfahren ΔE 12,3 bzw. 10,8, paperlesspaper-Standard 20,3 bzw. 18,1">

Gewählt ist Fehlerdiffusion in **linearem Licht** (Sierra Lite) mit der gemittelten Palette. Sie weicht rund 40 %
weniger ab als der damalige paperlesspaper-Standard, denn auch das Auge mischt die Punkte in Licht.

Zum Vergleich auf dem echten Panel steckt auch **[epdoptimize](https://github.com/paperlesspaper/epdoptimize)
1.4.2** von paperlesspaper in der Firmware:
- Voreinstellung «balanced»: Helligkeit in den Bereich des Panels gestaucht
- gamut-bewusste Projektion auf die nächste mischbare Farbe
- Floyd-Steinberg in sRGB-Werten

Der C++-Nachbau liefert **pixelgenau dasselbe** wie die Bibliothek selbst (in Node verglichen).
`DITHER_METHOD` in `config.h` wählt das Verfahren: `0` = gemessen, `1` = epdoptimize (derzeit eingestellt).

<img src="docs/img/dithering_methoden.png" width="800" alt="Dasselbe Foto und fünf Farbflächen, links mit dem Standardverfahren, rechts mit epdoptimize gerastert">

<sub>Rohe Panelpunkte, gerendert vom Code der Firmware. epdoptimize rechnet in sRGB-Werten statt in Licht: Mittelgrau
entsteht ohne Schwarz aus Rot, Grün, Blau und Weiss, Cyan aus Blau und Weiss. Das Standardverfahren macht aus Cyan
reines Blau, weil sich die Farbe nicht mischen lässt.</sub>

<details>
<summary><b>Mehr Bilder:</b> Panelfarben, Verfahren aus Distanz gesehen, Pixelansicht</summary>

<img src="docs/img/farben.png" width="652" alt="Links die sechs Farbcodes, die an das Panel gehen, rechts die gemessenen Panelfarben">

<img src="docs/img/dithering_vergleich.png" width="800" alt="Vergleich: Original, gewähltes Verfahren, paperlesspaper-Standard und naives Dithering">

<sub>Aus etwas Abstand gesehen, die Punkte in Licht gemischt. Verkleinert ein Browser die rohen Pixel, mischt er im
falschen Farbraum, und das gewählte Verfahren wirkt zu dunkel.</sub>

<img src="docs/img/dithering_zoom.png" width="741" alt="Pixelansicht der vier Varianten">
</details>

## Tests

| Test | Prüft | Ergebnis |
|---|---|---|
| [`tests/test_ics.py`](tests/test_ics.py) | iCal-Parser gegen [`recurring_ical_events`](https://github.com/niccokunzmann/python-recurring-ical-events), 105 Zeitfenster mit Serien, Ausnahmen und Sommerzeit | 737 Vergleiche, **0 Abweichungen** |
| derselbe Test, echter Google-Kalender | 2024 bis 2027, nicht im Repo | 402 Vergleiche, **0 Abweichungen** |
| [`tools/test_core.sh`](tools/test_core.sh) | Kern mit ASan und UBSan, SRF-Bildvarianten, beschädigte Bilder, APOD, Rangliste, Lüft-Coach, Anwesenheit, Warten auf das Panel, Dithering und über 50 Bildschirmzustände | 252 Prüfungen, **0 Fehler** |
| [`tests/test_net.py`](tests/test_net.py) | Downloads mit dem echten `HTTPClient` des ESP32-Kerns gegen einen Server, der Verbindungen abbricht, Antworten kürzt oder schweigt; Zugangsdaten nur beim eigenen Server | 11 Testfälle, **0 Fehler** |
| [`tests/test_ota.py`](tests/test_ota.py) und [`server/access.test.mjs`](server/access.test.mjs) | Testschlüssel, beschädigte Pakete, Versionskonflikte, Zugriff mit gültigem oder falschem JWT | lokal bestanden |
| SRF-Fotos und OTA am 19.12.2026 | 24 Bilder aus der SRF-Auswahl mit dem Firmware-Kern gerendert, Update über Cloudflare installiert | 24 von 24 mit Foto, zweimal [`running srf-480`](docs/logs/geraet_updates.log#L72) vom Gerät |
| Dithering gegen epdoptimize | C++-Nachbau gegen die Bibliothek in Node: Foto, Flächen, Verlauf | **pixelgenau gleich** |
| Updates am Gerät | Installieren und Bestätigen, absichtlicher Absturz (Rückfall, kein erneuter Versuch), ein Bit im Chiffretext, ein Zeichen im Manifest, Zugriff ohne Token | alles wie erwartet, [Log](docs/logs/geraet_updates.log) |
| am Gerät | Kaltstart, Timer, schnelles Wiederverbinden, Zeiten jeder Phase | [Log](docs/logs/geraet_aufwachen.log) |

<details>
<summary><b>Testausgaben und Befehle</b></summary>

<img src="docs/img/tests.png" width="650" alt="Terminal mit den Ergebnissen von Kalender-Test, Kern-Test und Dithering-Messung">

```bash
pip install -r tools/requirements.txt
python3 tests/test_ics.py                      # Kalender (oder --ics eigener.ics)
tools/test_core.sh                             # Kern, Bilder in host/build/test_core
python3 tests/test_net.py                      # Downloads, braucht den ESP32-Kern aus dem Schnellstart
python3 tests/test_ota.py                      # lokale Testpakete ohne Gerät
npm ci --prefix server && node --test server/access.test.mjs  # Node.js 24
python3 tools/dither_eval.py table --imgs DIR  # Dithering-Messung auf eigenen Bildern
python3 tools/docs_images.py                   # alle Bilder dieser README neu erzeugen
```

Die iCal-Testdaten decken täglich bis jährlich ab, mit INTERVAL, COUNT, UNTIL, BYDAY (auch «letzter Freitag»),
BYMONTHDAY, BYMONTH, EXDATE, verschobenen und abgesagten Einzelterminen, DURATION, gefalteten Zeilen und Umlauten.
</details>

## Wettersymbole

<img src="docs/img/wettersymbole.png" width="800" alt="Alle Wettersymbole mit deutscher Beschreibung">

Als Vektorformen gezeichnet (Signed Distance Fields), mit schwarzen Konturen, für alle WMO-Codes von Open-Meteo.

<details>
<summary><b>Hardware und Pins</b></summary>

| | |
|---|---|
| SoC | ESP32-S3, 8 MB PSRAM (OPI), 32 MB Flash, zwei App-Slots à 4,5 MB |
| Display | GDEP073E01, 7,3" Spectra 6, 800 × 480, Refresh 29 bis 31 s (gemessen) |
| EPD (SPI) | SCK 7, MOSI 9, CS 10, DC 11, RST 12, BUSY 13 |
| Tasten | GPIO 3 (rechts), 4 (Mitte), 5 (links), aktiv low, wecken aus dem Deep Sleep |
| LED | GPIO 6, aktiv low |
| Sensor | SHT40 an I2C (SDA 19, SCL 20, Adresse 0x44) |
| Akku | ADC GPIO 1, Freigabe GPIO 21, Teiler 1:2 |
| USB | CH340 an UART0, Log mit 115200 Baud |
| Board | ESP32S3 Dev Module, 32 MB Flash, OPI PSRAM, Partition «32M Flash (4.8MB APP/22MB LittleFS)» |

Der Refresh dauert länger als der 20-s-Timeout von GxEPD2. Die Firmware wartet selbst auf BUSY; «Busy Timeout!» im
Log ist harmlos.
</details>

<details>
<summary><b>Ordner</b></summary>

```
firmware/eink_dashboard/   Arduino-Sketch: config.h, secrets.example.h, net.cpp (Downloads), ota.cpp (Updates)
  src/core/                portabler Kern: Layout, iCal, Wetter, News, NASA-Bild, Benzin, Anwesenheit, Lüft-Coach, Dithering, Fonts
host/                      Mac-Vorschau mit demselben Kern, Demo-Daten
server/                    Update-Server (Docker Compose, nginx, JWT-Prüfung und Release-Empfang)
tests/                     Kalender-, Kern- und Download-Tests
tools/                     bauen, flashen, Release, Log, Vorschau, Messungen, README-Bilder
docs/                      Bilder und Messprotokolle
```
</details>

<details>
<summary><b>Werks-Firmware wiederherstellen</b></summary>

Vor dem ersten Flashen wurde der Flash mit `tools/backup_flash.sh` gesichert (nicht im Repo):

```bash
~/Library/Arduino15/packages/esp32/tools/esptool_py/*/esptool --port /dev/cu.usbserial-10 \
  --baud 230400 write-flash 0 backup/factory_firmware_0-0x1E90000.bin
```

Alternativ über das Web-Tool von Seeed (SenseCraft HMI).
</details>

## Fremdcode und Daten

u8g2-Fonts und Glyph-Decoder (BSD-2, olikraus) · stb_image (Public Domain / MIT) · GxEPD2 (GPL-3, ZinggJM) ·
ArduinoJson (MIT) · Sensirion SHT4x (BSD-3) · Dithering-Nachbau und Paletten-Messwerte aus
[epdoptimize](https://github.com/paperlesspaper/epdoptimize) (Apache-2.0, paperlesspaper,
[Lizenz und Änderungen](firmware/eink_dashboard/src/core/LICENSE-epdoptimize.txt)) · Wetter von Open-Meteo
(CC BY 4.0) · Astronomiebild des Tages von [NASA APOD](https://science.nasa.gov/apod/) (Bilder mit dem
Nachweis der jeweiligen Urheber; das Demobild ist synthetisch) · Benzinpreise von villoel.ch und TCS (ohne Gewähr) · [Kodak-Testbilder](https://r0k.us/graphics/kodak/)
· Update-Werkzeuge mit cryptography (Apache-2.0 / BSD) · Update-Server nginx (BSD-2) und jose (MIT)
