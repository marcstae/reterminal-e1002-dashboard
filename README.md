# reTerminal E1002: Kalender, Wetter und SRF-News auf E-Paper

Eigene Firmware für das **Seeed reTerminal E1002** (ESP32-S3, 7,3" E Ink Spectra 6, 800 × 480, sechs Farben).
Das Display holt sich alles selbst über das WLAN, zeigt Termine, Wetter, eine aktuelle Schweizer Meldung
und den Benzinpreis und schläft dazwischen. Ein Laptop ist nicht nötig.

<p align="center"><img src="docs/img/dashboard.png" width="800" alt="Dashboard: links Wetter, 24-Stunden-Kurve und Termine mit Datum, rechts eine SRF-Meldung über die ganze Höhe"></p>
<p align="center"><sub>Vorschau mit Demo-Daten, gerendert vom selben Code wie auf dem Gerät. Termine und Meldung sind erfunden, das Foto ist ein Kodak-Testbild.</sub></p>

## Was angezeigt wird

<img src="docs/img/aufbau.png" width="800" alt="Aufbau des Bildschirms mit nummerierten Bereichen">

| | Bereich | Quelle |
|---|---|---|
| 1 | Wetter jetzt: Symbol, Temperatur, gefühlt, Beschreibung, Max/Min, Regenrisiko, Wind | [Open-Meteo](https://open-meteo.com) (MeteoSwiss ICON-CH im Modellmix), ohne API-Key |
| 2 | Prognose der nächsten 4 Tage | Open-Meteo |
| 3 | 24 Stunden: Temperaturkurve, Regenwahrscheinlichkeit, Nacht schattiert | Open-Meteo |
| 4 | Wochentag, Datum, Kalenderwoche als Kopf des heutigen Tages | NTP, Zeitzone Europe/Zurich |
| 5 | Termine der nächsten 14 Tage, inkl. Serien, ganztägig und mehrtägig | privater iCal-Link (Google Kalender) |
| 6 | SRF-Meldung über die ganze Höhe: Bild, Dachzeile, Titel und Lead, rotiert durch die Top 6. Bleibt Platz, folgen die nächsten Schlagzeilen | SRF-RSS «Schweiz» |
| 7 | Raumklima, Sonnenauf- und -untergang, Benzinpreis, Akku, Zeitpunkt der Aktualisierung | SHT40-Sensor, [Villoel](https://www.villoel.ch/preise/) (Bleifrei 95), Akkuspannung |

Die Schrift der Meldung passt sich an: Titel und Lead erscheinen so gross, wie sie vollständig Platz haben.
Bei starkem Frost («-13°», «-12° -15°») werden Temperatur und Prognose eine Stufe kleiner gesetzt,
damit nichts überlappt.

**Tasten:** rechts oder Mitte zeigt die nächste Meldung und aktualisiert sofort, links zeigt die vorherige Meldung.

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

# 3. Gerät per USB-C anschliessen, einschalten, flashen
tools/flash.sh
tools/monitor.sh          # Log ansehen (Ctrl+C beendet)
```

Ort, News-Feed, Benzinpreis-Quelle, Intervall und Nachtpause stehen in [`config.h`](firmware/eink_dashboard/config.h).
Andere SRF-Feeds: `1646` (News allgemein), `19032223` (Das Neueste).

**Vorschau auf dem Mac**, ohne Gerät und mit demselben Code: `tools/preview.sh --demo` (Demo-Daten) oder
`tools/preview.sh` (live). Das Ergebnis liegt in `host/build/preview_look.png`.

## Wie es läuft

<img src="docs/img/ablauf.png" width="720" alt="Zeitlicher Ablauf eines Aufwachzyklus: 10 s Daten, 31 s Panel-Refresh">

- **Takt:** Aktualisierung jeweils kurz nach :00 und :30. Zwischen 23 und 6 Uhr ist Pause, nur um Mitternacht
  wechselt das Datum. Dazwischen liegt das Gerät im Deep Sleep.
- **Pro Durchgang** ist das Gerät rund 42 s wach, davon 31 s für den Refresh des Panels (am Gerät gemessen).
  Das WLAN ist in rund 1,6 s verbunden, ab dem zweiten Durchgang ohne Suchlauf (Kanal und Access Point gespeichert).
- **Benzinpreis:** Er ändert sich selten und wird deshalb nur alle 6 Stunden geladen. Der letzte Wert bleibt
  über den Deep Sleep erhalten. Gelingt 72 Stunden lang kein Abruf, verschwindet er aus der Fusszeile.
- **Robust:** HTTPS mit Zertifikatsprüfung. Die letzten erfolgreichen Downloads liegen im Flash-Cache, fehlt das
  Netz, erscheinen sie mit dem Vermerk «Daten alt». Ein Watchdog schickt das Gerät nach 3 Minuten sicher schlafen.
- **Akku:** Die Schätzung liegt bei rund 6 Wochen pro Ladung, realistisch 1 bis 2 Monate. Sie beruht auf
  ca. 1 mAh pro Durchgang und 35 Durchgängen pro Tag, die Akkukapazität ist nicht nachgemessen.

## Farben und Dithering

Das Panel kennt nur sechs Farben, und die sehen anders aus als reines RGB: Weiss ist ein helles Grau, Rot
ein dunkles Ziegelrot. Text, Symbole und Kurven zeichnet die Firmware deshalb direkt in diesen sechs Farben,
so bleiben sie gestochen scharf. Nur Fotos und leichte Tönungen werden gerastert.

<img src="docs/img/farben.png" width="652" alt="Links die sechs Farbcodes, die an das Panel gehen, rechts die gemessenen Panelfarben">

Welches Rasterverfahren (Dithering) Fotos am besten wiedergibt, ist **gemessen**
([`tools/dither_eval.py`](tools/dither_eval.py)):

- Jede Variante rastert die Testbilder. Mit vier publizierten Messungen echter Spectra-6-Panels wird simuliert,
  wie das Panel sie zeigt: [paperlesspaper](https://paperlesspaper.de) `epdoptimize`, aitjcize, boeber, legacy.
- Bewertet wird mit **S-CIELAB**. Das ist ein Farbabstand, der wie das Auge feine Punkte zusammenmischt
  (30 und 50 cm Abstand, Weissabgleich auf das Papierweiss). Kleiner ist besser.

<img src="docs/img/dithering_messung.png" width="720" alt="Balkendiagramm: gewähltes Verfahren ΔE 12,3 bzw. 10,8, paperlesspaper-Standard 20,3 bzw. 18,1">

**Gewählt:** Fehlerdiffusion **in linearem Licht** (Sierra Lite, Serpentine), Palette gemittelt über alle vier
Messungen, mit Schwarzpunktkompensation. Der grösste Hebel ist das lineare Licht, denn so mischt auch das Auge
die Punkte. Sättigungsanhebung und Fehlerdämpfung haben in der Messung verschlechtert. Die Rangfolge ist auf
beiden Bildsätzen gleich.

<img src="docs/img/dithering_vergleich.png" width="800" alt="Vergleich: Original, gewähltes Verfahren, paperlesspaper-Standard und naives Dithering">

<sub>Aus etwas Abstand gesehen, die Punkte sind in linearem Licht gemischt. Verkleinert ein Browser die rohen Pixel,
mischt er sie im falschen Farbraum. Dann wirkt das gewählte Verfahren zu dunkel und der Standard «richtig»,
obwohl dieser auf dem Panel deutlich zu hell und zu blass ist.</sub>

<img src="docs/img/dithering_zoom.png" width="741" alt="Pixelansicht der vier Varianten">

<sub>Pixelansicht, fünffach vergrössert.</sub>

## Tests

<img src="docs/img/tests.png" width="650" alt="Terminal mit den Ergebnissen von Kalender-Test und Dithering-Messung">

| Test | Was geprüft wird | Ergebnis |
|---|---|---|
| [`tests/test_ics.py`](tests/test_ics.py) | Der iCal-Parser der Firmware gegen die Referenz [`recurring_ical_events`](https://github.com/niccokunzmann/python-recurring-ical-events): 105 Fenster zu 14 Tagen, jeder Termin mit Start, Ende, «ganztags» und Titel. Die [Testdaten](tests/data/recurring.ics) decken täglich, wöchentlich, monatlich und jährlich ab, mit INTERVAL, COUNT, UNTIL, BYDAY (auch «letzter Freitag»), BYMONTHDAY, BYMONTH, EXDATE, verschobene und abgesagte Einzeltermine, Sommerzeitwechsel, DURATION, gefaltete Zeilen und Umlaute. | 730 Vergleiche, **0 Abweichungen** |
| gleicher Test mit dem echten Google-Kalender | 2024 bis 2027, 209 Fenster (die Kalenderdaten sind nicht im Repo) | 402 Vergleiche, **0 Abweichungen** |
| [`tools/dither_eval.py`](tools/dither_eval.py) | Dithering-Varianten auf 13 SRF-Newsbildern und 25 freien Kodak-Testbildern, jeweils mit synthetischem Farbkeil | gleiche Rangfolge, siehe oben |
| am Gerät | Kaltstart, Aufwachen per Timer, schnelles Wiederverbinden, Rotation der Meldungen, Zeiten jeder Phase | [Log](docs/logs/geraet_aufwachen.log) |

```text
== eink-dashboard boot 2, wake causes 0x10, rotation 1, PSRAM 8188 KB free
battery 4.15 V (100%), indoor 25.9 C / 46 %
Wi-Fi ok (fast, ch 1, -47 dBm) in 1602 ms
  weather.json: 2565 bytes in 2473 ms
  cal.ics: 80208 bytes in 2190 ms
  calendar: 8 occurrences in the next 14 days
  news.xml: 35578 bytes in 2787 ms
rendered in 1462 ms
panel refreshed in 31108 ms
sleeping 1753 s
```

```bash
pip install -r tools/requirements.txt
python3 tests/test_ics.py                         # Kalender-Test (oder --ics eigener.ics)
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
| Display | GDEP073E01, 7,3" Spectra 6, 800 × 480, Refresh ca. 31 s |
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
  secrets.example.h           Vorlage für secrets.h (WLAN, Kalender-Link)
  src/core/                   portabler Kern: Layout, iCal-Parser, Wetter, News, Benzinpreis, Dithering, Fonts
host/preview.cpp              Mac-Vorschau und Testwerkzeug mit demselben Kern
host/demo/                    Demo-Daten für Vorschau und README-Bilder
tests/                        Kalender-Test und Testkalender
tools/                        flashen, Log, Vorschau, Dithering-Messung, README-Bilder, Flash-Backup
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
(Angaben ohne Gewähr) · [Kodak-Testbilder](https://r0k.us/graphics/kodak/)
(von Kodak zur freien Nutzung freigegeben).
