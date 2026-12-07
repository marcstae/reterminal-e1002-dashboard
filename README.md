# reTerminal E1002: Kalender, Wetter und SRF-News auf E-Paper

Eigene Firmware für das **Seeed reTerminal E1002** (ESP32-S3, 7,3" E Ink Spectra 6, 800 × 480, sechs Farben).
Das Display holt sich alles selbst über das WLAN, zeigt Termine, Wetter, bei jedem Refresh eine neue
SRF-Top-Meldung und den Benzinpreis und schläft dazwischen. Ein Laptop ist nicht nötig.

<p align="center"><img src="docs/img/dashboard.png" width="800" alt="Dashboard aus abgerundeten Kacheln auf Schwarz: Datum, Wetter jetzt, 24 Stunden, Termine, 4 Tage, SRF-Meldung und Benzinpreis"></p>
<p align="center"><sub>Vorschau mit Demo-Daten, gerendert vom selben Code wie auf dem Gerät. Termine und Meldung sind erfunden, das Foto ist ein Kodak-Testbild.</sub></p>

## Was angezeigt wird

<img src="docs/img/aufbau.png" width="800" alt="Aufbau des Bildschirms mit nummerierten Bereichen">

| | Kachel | Quelle |
|---|---|---|
| 1 | Datum: Tag, Wochentag, Monat, Kalenderwoche | NTP, Zeitzone Europe/Zurich |
| 2 | Wetter jetzt: Symbol, Temperatur, gefühlt, Beschreibung, daneben heute Max, Min, Regenrisiko und Wind mit Symbolen | [Open-Meteo](https://open-meteo.com) (MeteoSwiss ICON-CH im Modellmix), ohne API-Key |
| 3 | 24 Stunden: Temperaturkurve, Regenwahrscheinlichkeit, Nacht minutengenau schattiert, an ihren Rändern Sonnenunter- und -aufgang | Open-Meteo |
| 4 | Termine (siehe unten), mit dem Wetter zur Startzeit | privater iCal-Link (Google Kalender), Open-Meteo |
| 5 | Die nächsten 4 Tage: Symbol, Max und Min. Die Kachel ist genau so breit wie ihr Inhalt, den Rest bekommen die Termine | Open-Meteo |
| 6 | SRF-Meldung: Bild, Dachzeile, Titel und Lead, bei jedem Refresh eine neue Top-Meldung (siehe unten) | SRF-RSS «Schweiz» und SRF-News-Startseite |
| 7 | Benzin (Bleifrei 95) bei Villoel und im Schweizer Durchschnitt. Die Kachel ist grün, wenn sich die Fahrt zu Villoel lohnt, sonst rot | [Villoel](https://www.villoel.ch/preise/), [TCS](https://www.tcs.ch/de/camping-reisen/reiseinformationen/wissenswertes/fahrkosten-gebuehren/benzinpreise-schweiz.php) |
| 8 | Statuszeile: Raumklima, Tageslicht-Band (24 Stunden, Tag gelb, Nacht blau, weisse Jetzt-Markierung, Tageslänge und Veränderung bis morgen), Hinweise wie «Daten alt», ein schwacher Akku oder «Lüften» farbig hinterlegt, Akku, Zeitpunkt der Aktualisierung | SHT40-Sensor, Open-Meteo, Akkuspannung |

Das Raster: abgerundete Kacheln auf Schwarz («Bento»), Farbe trägt Bedeutung (Benzin grün oder rot, rot für «heute»
und was Aufmerksamkeit braucht). Kacheltitel gibt es keine, die Inhalte erklären sich selbst.

**Termine:** Heute und morgen erscheinen immer und ausführlich: ein kleiner Tagestitel, ganztägige Termine als gelbe
Chips nebeneinander, dann Zeit, Titel und Ort mit Pin. Ein laufender Termin hat einen roten Punkt und seine Endzeit («● –13:00»). Die Titelspalte
beginnt direkt nach der breitesten angezeigten Zeit, mit etwas Luft dazwischen.
Spätere Tage erscheinen nur, wenn der ganze Tag Platz hat, mit einer Zeile pro Termin und dem Datum links; so wird
nichts abgeschnitten und es braucht kein «+ 3 weitere». Feine gepunktete Linien trennen die Tage. Rechts steht das
**Wetter am Termin** (Symbol und Temperatur zur Startzeit, aus der stündlichen Prognose): immer, wenn Titel und Ort
daneben ganz Platz haben, sonst nur bei Regen oder Schnee. Wird es eng, wird zuerst der Ort gekürzt, dann der Titel.

**Meldung:** Die Schrift passt sich an. Titel und Lead erscheinen so gross, wie sie vollständig Platz haben; dafür wird
zuerst das Foto flacher (140 bis 100 px), erst dann die Schrift kleiner. Bei starkem Frost («-24°», «-12° -15°»)
werden Temperatur und Prognose kleiner gesetzt, damit nichts überlappt.

## Lüft-Coach

<img src="docs/img/lueften.png" width="800" alt="Einblendung «Jetzt lüften»: 5 Minuten Fenster weit auf, Balken für das Wasser in der Luft innen und aussen und für die kalte Wandecke, daneben der Verlauf der Raumfeuchte">

<img src="docs/img/lueften_varianten.png" width="800" alt="Drei Varianten: feuchte Raumluft in Blau, Hitze in Grün, nach dem Ausblenden der kleine Hinweis «Lüften» in der Statuszeile">

Der Raumsensor misst Temperatur und Feuchte, Open-Meteo liefert die Werte draussen. Wenn Lüften jetzt etwas bringt,
erscheint gross über dem Dashboard «Jetzt lüften», mit Dauer, Begründung und den Zahlen dahinter: links als Balken
(Wasser in der Luft innen und aussen, die kalte Wandecke gegen die Schimmelgrenze), rechts als Graph (die Raumfeuchte
der letzten 12 Stunden oder bei Hitze die nächsten 12 Stunden mit dem Lüftfenster). Blau bei Feuchte, rot wenn es
dringend ist, grün zum Abkühlen. Die **grüne Taste** (ganz rechts) blendet die Meldung aus; danach erinnert drei Stunden lang nur
der kleine Hinweis «Lüften» in der Statuszeile. Ohne Tastendruck erscheint die grosse Meldung höchstens zweimal
hintereinander, dann ebenfalls drei Stunden nur der Hinweis.

Die Regeln, aus den Empfehlungen von Verbraucherzentrale, Umweltbundesamt und BFE:

- **Lüften trocknet nur, wenn draussen weniger Wasser in der Luft ist.** Verglichen wird die absolute Feuchte in Gramm
  pro Kubikmeter, nicht die Prozentzahl: kalte Winterluft mit 85 % enthält weit weniger Wasser als Raumluft mit 60 %.
- **Massgebend ist die kälteste Stelle der Aussenwand.** Ihre Temperatur folgt aus dem Temperaturfaktor
  f<sub>Rsi</sub>: θ<sub>Ecke</sub> = θ<sub>aussen</sub> + f<sub>Rsi</sub> · (θ<sub>innen</sub> − θ<sub>aussen</sub>). Heute verlangt
  DIN 4108-2 mindestens 0,70; für das Haus von 1970 (renoviert 1990) ist 0,60 eingestellt (`AIR_FRSI`). Ab 80 %
  Feuchte an dieser Stelle droht Schimmel, über 100 % schlägt sich Wasser nieder. Der Coach meldet sich ab 80 % in
  der Ecke oder 62 % im Raum, dringend ab 85 % bzw. 70 %; im Altbau heisst das im Winter etwa ab 50 % Raumfeuchte.
- **Stosslüften statt Kippen:** im Winter etwa 5 Minuten, bei Frost oder Wind kürzer, bei milder Luft länger
  (bis 20 Minuten).
- **Hitze:** ab 26 °C innen, wenn es draussen mindestens 3° kühler und nicht schwüler ist, am besten quer lüften;
  tagsüber Fenster zu und beschatten.
- **Die Wand ist träge:** Für die Wandecke zählt das Mittel der Aussentemperatur der letzten 24 Stunden, nicht
  die kalte Morgenstunde. Bei einem Kälteeinbruch ist die Wand also zuerst noch warm, nach Frost noch kalt.
- **Hysterese:** Einmal aktiv, bleibt der Coach an, bis die Ecke unter 76 % bzw. der Raum unter 58 % fällt (bei Hitze:
  bis innen unter 25 °C). In diesem Nachlauf erscheint nur der kleine Hinweis «Lüften», nie die grosse Meldung. Jede
  Empfehlung hält nur sich selbst am Leben, «Hitze» verlängert nicht «Feuchte» und umgekehrt.
- **Nur mit aktuellen Werten:** Der Coach rechnet nur mit frisch geladenem Wetter, nie mit einer alten Kopie aus dem
  Cache. Solange die grosse Meldung das Dashboard verdeckt, wird keine SRF-Meldung verbraucht.
- Die Rechnung ist eine Abschätzung, keine Messung an der Wand. Wer es genau wissen will, misst an einem kalten Tag
  mit einem Infrarot-Thermometer die kälteste Ecke: f<sub>Rsi</sub> = (θ<sub>Ecke</sub> − θ<sub>aussen</sub>) /
  (θ<sub>innen</sub> − θ<sub>aussen</sub>), und trägt den Wert als `AIR_FRSI` ein.

**Welche Meldung erscheint?** Beide SRF-Feeds sind redaktionell sortiert, das Wichtigste steht oben. Die Firmware
führt sie zu einer Rangliste zusammen (Reciprocal Rank Fusion: was in beiden Feeds weit oben steht, kommt zuerst)
und berücksichtigt nur News-Artikel der letzten 36 Stunden (ohne Quiz), davon die besten 24. Bei jedem Refresh erscheint eine
Meldung, die noch nicht gezeigt wurde, abgestimmt auf die Tageszeit:

- **Wenn ihr meistens hinschaut** (6:30–8:30, 11:30–13:00, 16:00–23:00, in `config.h` einstellbar) oder eine Taste
  drückt: die wichtigste noch nicht gezeigte Meldung unter den Top 16. Sind alle gezeigt, lieber eine Top-8-Meldung
  wiederholen, die am längsten nicht mehr dran war, als eine schwache zu zeigen.
- **Dazwischen:** Meldungen ab Rang 9, damit die wichtigen nicht verpuffen, wenn niemand hinschaut.

`host/build/preview day host/demo` (oder ein Ordner mit echten Feeds) simuliert einen ganzen Tag und zeigt, welche Meldung bei welchem Refresh erscheint.

**Lohnt sich die Fahrt zu Villoel?** Hin und zurück sind es 13 km, das Auto braucht 11,37 l/100 km, also
kostet die Fahrt 13 × 11,37 / 100 = 1,48 l Benzin, bei 1.75 Fr./l rund 2.59 Fr. Villoel ist mit 1.75 gegenüber
dem Schweizer Durchschnitt von 1.83 um 8 Rp./l günstiger, die Fahrt ist also ab 2.59 / 0.08 ≈ 32,4 l bezahlt,
aufgerundet 33 l (Preise vom 27.11.2026). Die Firmware rechnet das bei jedem Refresh mit den aktuellen Preisen
und zeigt das Ergebnis in der Benzin-Kachel:
grün mit Häkchen («Hinfahren lohnt ab 33 l»), wenn das bei einer üblichen Tankfüllung von 50 l erreicht wird,
sonst rot mit Kreuz («lohnt erst ab 130 l», etwa bei einem Durchschnitt von 1.77, oder «lohnt nicht», wenn
Villoel nicht günstiger ist). Strecke, Verbrauch und Tankmenge stehen in
`config.h`. Für die nächstgelegene Tankstelle (Sonnenland Windisch) gibt es keine abrufbaren Preise, deshalb
dient der Schweizer Durchschnitt als Vergleich.

**Tasten:** die grüne Taste (ganz rechts) blendet den Lüft-Coach aus, wenn er gerade gross angezeigt wird; sonst zeigt sie oder die mittlere Taste die nächste Meldung und aktualisiert sofort, links blättert zurück durch die
bereits gezeigten Meldungen. **Eine Taste 5 Sekunden halten** (die LED blinkt dreimal): Pause, das Bild wird gelöscht
und das Gerät schläft, bis wieder eine Taste gedrückt wird, z. B. für die Ferien.

## Schnellstart

```bash
# 1. Werkzeuge (einmalig)
brew install arduino-cli
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@4.0.0
arduino-cli lib install GxEPD2 ArduinoJson "Sensirion I2C SHT4x"

# 2. Zugangsdaten eintragen (die Datei ist in .gitignore)
cp firmware/eink_dashboard/secrets.example.h firmware/eink_dashboard/secrets.h
#    WLAN-Name, WLAN-Passwort und die «Privatadresse im iCal-Format» des Google-Kalenders
#    (optional: Update-Server und Token, siehe «Updates über das Netz»)

# 3. Gerät per USB-C anschliessen, einschalten, flashen
tools/flash.sh            # der erste Build legt auch die Update-Schlüssel an (~/.config/reterminal-ota)
tools/monitor.sh          # Log ansehen (Ctrl+C beendet)

# später: neue Firmware ohne Kabel verteilen
tools/release.sh
```

Ort, News-Feed, Benzinpreis-Quelle, Intervall und Nachtpause stehen in [`config.h`](firmware/eink_dashboard/config.h).
Nur Inland-Meldungen: `NEWS_RSS_URL2` leer lassen. Weiterer SRF-Feed: `19032223` (Das Neueste, nach Zeit statt Wichtigkeit sortiert).

**Vorschau auf dem Mac**, ohne Gerät und mit demselben Code: `tools/preview.sh --demo` (Demo-Daten) oder
`tools/preview.sh` (live). Das Ergebnis liegt in `host/build/preview_look.png`.

## Wie es läuft

<img src="docs/img/ablauf.png" width="720" alt="Zeitlicher Ablauf eines Kaltstarts: 15 s WLAN und Daten, 6 s Benzinpreise, 1,4 s Zeichnen, 29 s Panel-Refresh">

- **Takt:** Aktualisierung jeweils kurz nach :00 und :30. Zwischen 23 und 6 Uhr ist Pause, nur um Mitternacht
  wechselt das Datum. Dazwischen liegt das Gerät im Deep Sleep.
- **Pro Durchgang:** Gemessen ist ein Kaltstart nach dem Flashen am 28.11.2026 ([Log](docs/logs/geraet_aufwachen.log)).
  Die geloggten Phasen ergeben 52 s: knapp 15 s für WLAN und Downloads (zwei News-Feeds, davon 2,7 s das Foto der
  Meldung), 6,1 s für die beiden Benzinpreise, die im Alltag nur alle 6 bzw. 12 Stunden anfallen, 1,4 s zum
  Zeichnen und 29,3 s für den Refresh des Panels. Ein gewöhnlicher Durchgang dauert damit rund 45 s. Nicht einzeln
  geloggt ist der Zeitabgleich.
  Das WLAN ist in rund 1,6 s verbunden, ab dem zweiten Durchgang ohne Suchlauf (Kanal und Access Point gespeichert).
- **Benzinpreis:** Er ändert sich selten. Der Villoel-Preis wird deshalb nur alle 6 Stunden geladen, der
  Schweizer Durchschnitt des TCS (aktualisiert alle 1 bis 3 Wochen) alle 12 Stunden. Die letzten Werte bleiben über
  den Deep Sleep erhalten. Der Villoel-Preis verschwindet nach 72 Stunden ohne erfolgreichen Abruf, der Durchschnitt,
  wenn die neueste TCS-Zeile älter als 45 Tage ist.
- **Displaypflege** nach den Hinweisen von Seeed (kein Bild länger als einen Tag stehen lassen, bei längerem
  Nichtgebrauch löschen, selten auffrischen): Im Normalbetrieb wird alle 30 Minuten und um Mitternacht neu
  gezeichnet. Ohne WLAN wird spätestens nach 20 Stunden neu gezeichnet. Sinkt der Akku auf 5 %, ersetzt ein fast
  leerer Bildschirm «Akku leer» das Dashboard, bevor das Gerät ausgeht; danach prüft es nur alle 2 Stunden den Akku,
  ohne das Display aufzufrischen, und startet nach dem Laden von selbst. Dazu kommt die Pause per langem Tastendruck.
- **Updates:** Nach WLAN und Uhrzeit prüft das Gerät, ob es neue Firmware gibt (siehe
  [Updates über das Netz](#updates-über-das-netz)).
- **Robust:** HTTPS mit Zertifikatsprüfung. Die letzten erfolgreichen Downloads liegen im Flash-Cache; nur eine
  vollständige, lesbare Antwort ersetzt die alte Kopie. Schlägt ein Download fehl, steht «Daten alt» in der
  Statuszeile, ohne WLAN «offline». Hängt ein Server, bricht der Verbindungsaufbau nach 15 s ab, und nach 100 s
  beginnt kein Download mehr, damit das Display sicher aufgefrischt wird; ein Watchdog schickt das Gerät nach
  3 Minuten sicher schlafen. Ohne Uhrzeit (nach einem Stromausfall ohne Zeitserver) zeigt es einen Hinweis statt
  eines Dashboards vom 1. Januar 1970.
- **Akku:** Die Schätzung liegt bei gut 5 Wochen pro Ladung (knapp 40 Tage). Gerechnet ist wie bisher mit ca. 1 mAh
  pro 42 s Wachzeit, also rund 1,1 mAh für einen Durchgang von 45 s, und 35 Durchgängen pro Tag (06:00 bis 22:30
  alle 30 Minuten, dazu Mitternacht), dazu die Benzinabrufe mit zusammen rund 16 s pro Tag: gut 38 mAh pro Tag. Mit
  den bisher angenommenen rund 1500 mAh nutzbarer Kapazität reicht das für 39 Tage. Stromverbrauch und
  Akkukapazität sind nicht nachgemessen.

## Updates über das Netz

Neue Firmware kommt ohne USB-Kabel aufs Gerät: `tools/release.sh` baut sie, verschlüsselt und signiert sie auf
dem Mac und legt sie per `ssh dev` auf einen kleinen Update-Server (nginx im Docker-Container, erreichbar über
einen Cloudflare Tunnel). Das Gerät schaut bei jedem Aufwachen nach, ob es eine neuere Version gibt, installiert
sie und startet sie sofort.

**Sicherheitsmodell.** Die Firmware enthält WLAN-Passwort und Kalender-Link. Cloudflare beendet TLS an seinem Rand
und könnte den Inhalt einer Verbindung sehen. Deshalb ist nicht nur die Verbindung, sondern **die Datei selbst** Ende
zu Ende geschützt, ähnlich wie bei SSH:

| Schicht | Wie | Schützt vor |
|---|---|---|
| Vertraulichkeit | AES-256-GCM, neuer Zufalls-Nonce pro Release. Der Schlüssel liegt auf dem Mac und im Gerät, nie auf dem Server | Mitlesen durch Cloudflare, den Server oder jemanden, der ihn übernimmt |
| Echtheit | ECDSA-P-256-Signatur über das Manifest (Version, Grösse, SHA-256, Nonce). Der private Schlüssel verlässt den Mac nie | untergeschobener Firmware, auch von jemandem, der den AES-Schlüssel aus einem Gerät ausliest |
| Integrität | Das Gerät entschlüsselt beim Herunterladen, prüft GCM-Tag, SHA-256 und das ESP-Image. Erst dann wird die neue Firmware aktiv | kaputten oder manipulierten Downloads |
| Kein Downgrade | nur höhere Versionsnummern, nur das passende Board | Zurückspielen alter Versionen mit bekannten Fehlern |
| Zugang | Cloudflare Access mit Service Token; nginx liefert ohne Access-Kennung nichts aus | Abrufen durch Fremde |
| Server | nur Chiffretext, schreibgeschützter Container ohne Rechte, Port nur auf der Docker-Bridge | Ausbreitung bei einer Lücke |
| Notbremse | Die neue Firmware gilt erst, wenn sie online war, den Update-Server erreicht und das Dashboard gezeichnet hat, sonst startet das Gerät beim nächsten Aufwachen wieder die alte | einem Update, das das Gerät lahmlegt oder keine weiteren Updates mehr holen kann |

Kein Update unter 30 % Akku. Ein fehlgeschlagenes Update stört das Dashboard nie; nach drei Fehlversuchen
wartet das Gerät auf die nächste Version. Wer das Gerät in der Hand hat, kann den Flash weiterhin auslesen, wie bisher.
Dagegen hilft nur Flash Encryption per eFuse, die unumkehrbar ist und bewusst nicht aktiviert wurde.

**Einmal einrichten**

1. **Server auf `dev`:** `server/compose.yaml` und `server/nginx.conf` nach `~/docker-compose/reterminal-ota/`,
   die Releases liegen in `~/docker-data/reterminal-ota/releases/`. Dann `docker compose up -d`. Ein Update des
   Images geht mit `docker compose pull && docker compose up -d`.
2. **Cloudflare Zero Trust:**
   - Im bestehenden Tunnel einen Public Hostname anlegen, z. B. `updates.<domain>`, mit dem Dienst `http://172.17.0.1:8187`.
   - Unter *Access › Service Auth* ein Service Token erstellen.
   - Unter *Access › Applications* eine Self-hosted-Applikation für diesen Hostname anlegen, mit einer Policy
     *Action: Service Auth* und *Include: Service Token*.
   - Optional eine WAF-Rate-Limit-Regel.
   - WAF-Regeln, die Skripte herausfordern (z. B. User-Agents mit `curl` oder `httpclient`), dürfen den User-Agent
     des Geräts (`eink-dashboard/…`) nicht treffen, sonst bleibt es an der Challenge hängen.
3. **`secrets.h`:** `OTA_URL`, `CF_ACCESS_CLIENT_ID` und `CF_ACCESS_CLIENT_SECRET` eintragen (siehe `secrets.example.h`).
4. **Einmal per USB flashen:** `tools/flash.sh`. Der erste Build legt die Schlüssel in `~/.config/reterminal-ota/`
   an. Diesen Ordner sicher sichern: Ohne ihn gehen Updates nur noch per USB.

**Im Alltag:** `tools/release.sh`. Das Gerät installiert die neue Version beim nächsten Aufwachen, das Log
(`tools/monitor.sh`) zeigt Zeilen mit `ota:`. Die Version ist die Bauzeit (`JJMMTTHHMM`); sie steht beim Start im Log.

**Schlüssel wechseln:** `.venv/bin/python3 tools/ota_tool.py rotate`, danach `tools/flash.sh` per USB. Absichtlich nicht
über das Netz: Wäre der alte Schlüssel verraten, würde das Update, das den neuen Schlüssel bringt, ihn gleich mitverraten.

## Farben und Dithering

Das Panel kennt nur sechs Farben. Text, Symbole und Kurven zeichnet die Firmware direkt in diesen Farben, damit
sie scharf bleiben; nur Fotos werden gerastert. Welches Rasterverfahren Fotos am besten wiedergibt, ist **gemessen**
([`tools/dither_eval.py`](tools/dither_eval.py)): Jede Variante rastert 13 SRF-Newsbilder und 25 Kodak-Testbilder,
das Ergebnis wird mit vier publizierten Messungen echter Spectra-6-Panels simuliert und mit **S-CIELAB** bewertet,
einem Farbabstand, der wie das Auge feine Punkte mischt (kleiner ist besser).

<img src="docs/img/dithering_messung.png" width="720" alt="Balkendiagramm: gewähltes Verfahren ΔE 12,3 bzw. 10,8, paperlesspaper-Standard 20,3 bzw. 18,1">

**Gewählt:** Fehlerdiffusion in **linearem Licht** (Sierra Lite) mit der über alle Messungen gemittelten Palette.
Sie weicht rund 40 % weniger ab als der verbreitete paperlesspaper-Standard; der grösste Hebel ist das lineare Licht,
denn so mischt auch das Auge die Punkte.

<details>
<summary><b>Bilder dazu</b>: Panelfarben, Vergleich der Verfahren, Pixelansicht</summary>

<img src="docs/img/farben.png" width="652" alt="Links die sechs Farbcodes, die an das Panel gehen, rechts die gemessenen Panelfarben">

<img src="docs/img/dithering_vergleich.png" width="800" alt="Vergleich: Original, gewähltes Verfahren, paperlesspaper-Standard und naives Dithering">

<sub>Aus etwas Abstand gesehen (Punkte in linearem Licht gemischt). Verkleinert ein Browser die rohen Pixel, mischt er
im falschen Farbraum, dann wirkt das gewählte Verfahren zu dunkel.</sub>

<img src="docs/img/dithering_zoom.png" width="741" alt="Pixelansicht der vier Varianten">
</details>

## Tests

<img src="docs/img/tests.png" width="650" alt="Terminal mit den Ergebnissen von Kalender-Test und Dithering-Messung">

| Test | Was geprüft wird | Ergebnis |
|---|---|---|
| [`tests/test_ics.py`](tests/test_ics.py) | Der iCal-Parser der Firmware gegen die Referenz [`recurring_ical_events`](https://github.com/niccokunzmann/python-recurring-ical-events): 105 Fenster zu 14 Tagen, jeder Termin mit Start, Ende, «ganztags» und Titel. Die [Testdaten](tests/data/recurring.ics) decken täglich, wöchentlich, monatlich und jährlich ab, mit INTERVAL, COUNT, UNTIL, BYDAY (auch «letzter Freitag»), BYMONTHDAY, BYMONTH, EXDATE, verschobene und abgesagte Einzeltermine, Sommerzeitwechsel (auch ganztägige Serien darüber), DURATION, gefaltete Zeilen und Umlaute. | 737 Vergleiche, **0 Abweichungen** |
| gleicher Test mit dem echten Google-Kalender | 2024 bis 2027, 209 Fenster (die Kalenderdaten sind nicht im Repo) | 402 Vergleiche, **0 Abweichungen** |
| [`tools/test_core.sh`](tools/test_core.sh) | Der portable Kern mit AddressSanitizer und UndefinedBehaviorSanitizer: Zeilenumbruch, Kalenderwoche, Datum der Meldungen, Rangliste und Auswahl der Meldungen (Quiz-Filter, Hauptzeit, dazwischen, alles gezeigt), Benzin-Parser und Lohnt-sich-Rechnung, Lüft-Coach (absolute Feuchte, Wandecke im Altbau, Mittel der letzten 24 Stunden, Hysterese je Empfehlung, Hitze), alte Wettertage sowie 42 Bildschirmzustände: ohne Wetter, News oder Kalender, Foto 1×1, alle Werte leer, −24° und 38°, Akku leer, überlange Texte, 30 Termine, verschiedene Tageszeiten, alle Lüft-Varianten bis Kondenswasser, volle Statuszeile | 138 Prüfungen, **0 Fehler**, keine Speicherfehler |
| [`tools/dither_eval.py`](tools/dither_eval.py) | Dithering-Varianten auf 13 SRF-Newsbildern und 25 freien Kodak-Testbildern, jeweils mit synthetischem Farbkeil | gleiche Rangfolge, siehe oben |
| am Gerät | Kaltstart, Aufwachen per Timer, schnelles Wiederverbinden, Wechsel der Meldungen, Zeiten jeder Phase | [Log](docs/logs/geraet_aufwachen.log) |

Der gemessene Kaltstart vom 28.11.2026 ([vollständiges Log](docs/logs/geraet_aufwachen.log)):

```text
== eink-dashboard boot 1, wake causes 0x1, PSRAM 8188 KB free
battery 4.16 V (100%), indoor 24.1 C / 47 %
Wi-Fi ok (scan, ch 1, -51 dBm) in 1601 ms
  weather.json: 2586 bytes in 2791 ms
  cal.ics: 81936 bytes in 2216 ms
  calendar: 8 occurrences in the next 14 days
  news.xml: 35891 bytes in 2735 ms
  news2.xml: 48304 bytes in 2778 ms
  news (new, in between, 1 shown, 24 top stories): Steht die «Ära Sánchez» vor dem Ende?
  fuel: 23920 bytes in 1867 ms, Bleifrei 95 1.710
  fuel average: 469266 bytes in 4240 ms, 1.83 from 24.11.2026
  photo.jpg: 18544 bytes in 2671 ms
rendered in 1369 ms
panel refreshed in 29259 ms
sleeping 1741 s
```

```bash
pip install -r tools/requirements.txt
python3 tests/test_ics.py                         # Kalender-Test (oder --ics eigener.ics)
tools/test_core.sh                                # Grenzfälle des Kerns, Bilder in host/build/test_core
python3 tools/dither_eval.py table --imgs DIR      # Dithering-Messung auf eigenen Bildern
python3 tools/docs_images.py                      # alle Bilder in diesem README neu erzeugen
```

## Wettersymbole

<img src="docs/img/wettersymbole.png" width="800" alt="Alle Wettersymbole mit deutscher Beschreibung">

Die Symbole sind als Vektorformen gezeichnet (Signed Distance Fields) und bekommen schwarze Konturen.
Sie decken alle WMO-Wettercodes ab, die Open-Meteo liefert.

<details>
<summary><b>Hardware und Pins</b></summary>

| | |
|---|---|
| SoC | ESP32-S3, 8 MB PSRAM (OPI), 32 MB Flash |
| Display | GDEP073E01, 7,3" Spectra 6, 800 × 480, Refresh ca. 29 bis 31 s (gemessen) |
| EPD (SPI) | SCK 7, MOSI 9, CS 10, DC 11, RST 12, BUSY 13 |
| Tasten | GPIO 3 (rechts), 4 (Mitte), 5 (links), aktiv low, wecken aus dem Deep Sleep |
| LED | GPIO 6, aktiv low (leuchtet bei Tastendruck) |
| Sensor | SHT40 an I2C (SDA 19, SCL 20, Adresse 0x44) |
| Akku | ADC GPIO 1, Freigabe GPIO 21, Teiler 1:2 |
| USB | CH340 an UART0, das Log läuft mit 115200 Baud |
| Board-Einstellungen | ESP32S3 Dev Module, 32 MB Flash, OPI PSRAM, Partition «32M Flash (4.8MB APP/22MB LittleFS)» |

Der Panel-Refresh dauert länger als der 20-s-Timeout von GxEPD2. Die Firmware wartet deshalb selbst auf BUSY,
die Meldung «Busy Timeout!» im Log ist harmlos.
</details>

<details>
<summary><b>Ordner</b></summary>

```
firmware/eink_dashboard/      Arduino-Sketch (das kommt aufs Gerät)
  config.h                    Ort, Feed, Intervalle, Nachtpause
  secrets.example.h           Vorlage für secrets.h (WLAN, Kalender-Link, Update-Server)
  ota.cpp, net.cpp            Updates über das Netz, Downloads
  src/core/                   portabler Kern: Layout, iCal-Parser, Wetter, News, Benzinpreis, Lüft-Coach, Dithering, Fonts
host/preview.cpp              Mac-Vorschau und Testwerkzeug mit demselben Kern
host/demo/                    Demo-Daten für Vorschau und README-Bilder
tests/                        Kalender-Test, Grenzfall-Test des Kerns, Testkalender
server/                       Update-Server (Docker Compose, nginx)
tools/                        bauen, flashen, Release, Log, Vorschau, Kern-Test, Dithering-Messung, README-Bilder, Flash-Backup
docs/img, docs/logs           Bilder und Messprotokolle
```
</details>

<details>
<summary><b>Werks-Firmware wiederherstellen</b></summary>

Vor dem ersten Flashen wurde der Flash mit `tools/backup_flash.sh` gesichert (nicht im Repo). Zurückspielen:

```bash
~/Library/Arduino15/packages/esp32/tools/esptool_py/*/esptool --port /dev/cu.usbserial-10 \
  --baud 230400 write-flash 0 backup/factory_firmware_0-0x1E90000.bin
```

Alternativ lässt sich die Original-Firmware (SenseCraft HMI) über das Web-Tool von Seeed flashen.
</details>

## Fremdcode und Daten

u8g2-Fonts und Glyph-Decoder (BSD-2, olikraus) · stb_image (Public Domain / MIT) · GxEPD2 (GPL-3, ZinggJM) ·
ArduinoJson (MIT) · Sensirion SHT4x (BSD-3) · Paletten-Messwerte aus paperlesspaper `epdoptimize` (Apache-2.0)
und den dort referenzierten Messungen · Wetterdaten von Open-Meteo (CC BY 4.0) · Benzinpreis von villoel.ch
und Schweizer Durchschnitt vom TCS (Angaben ohne Gewähr) · [Kodak-Testbilder](https://r0k.us/graphics/kodak/)
(von Kodak zur freien Nutzung freigegeben) · Update-Werkzeuge: Python-Paket cryptography (Apache-2.0 / BSD),
Update-Server: nginx (BSD-2).
