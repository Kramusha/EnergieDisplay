# Energie-Display Garage

Ein kleines Touch-Display für die Garage, das den aktuellen Energiefluss des Hauses zeigt – **Netz, PV-Erzeugung, Batteriespeicher und Verbrauch** – und drei Betriebsmodi sowie das Garagentor per Fingertipp auslöst.

Die Werte kommen von einem **Loxone Miniserver** (per Modbus TCP). Die Tasten senden ihre Befehle per **MQTT** an einen **LoxBerry**, der sie an Loxone weitergibt.

![Vorschau der beiden Bildschirme](docs/vorschau.png)

*Vorschau: links die Hauptseite, rechts das Menü mit den drei Modi. Das Bild ist nachgezeichnet und kein Foto, die Werte sind Beispiele.*

---

## Inhalt

1. [Was kann das Display?](#was-kann-das-display)
2. [Was du brauchst](#was-du-brauchst)
3. [Einrichtung Schritt für Schritt](#einrichtung-schritt-für-schritt)
4. [Loxone einrichten](#loxone-einrichten)
5. [Bedienung](#bedienung)
6. [Updates ohne Kabel (OTA)](#updates-ohne-kabel-ota)
7. [Anpassen](#anpassen)
8. [Fehlersuche](#fehlersuche)
9. [Technische Details](#technische-details)

---

## Was kann das Display?

- Zeigt **vier Kacheln**: PV, Netz, Speicher (mit Ladestand in %) und Verbrauch.
- **Netz** wird rot bei Bezug und grün bei Einspeisung, aber erst ab 200 W. So flackert die Farbe nicht, wenn der Speicher um den Nullpunkt pendelt.
- **Datum und Uhrzeit** oben (automatisch aus dem Internet), dazu die Statusanzeige für **WLAN** und **MQTT** (grün = verbunden, rot = getrennt).
- Ein **Garagentor-Button** direkt auf der Hauptseite.
- Ein **Menü** mit drei Tasten für die Modi *Max Power*, *Normal* und *Überschuss*. Der gerade aktive Modus ist farbig hervorgehoben.
- Unten auf der Hauptseite steht die **IP-Adresse** des Displays, die du in Loxone brauchst.
- **Updates per WLAN**: Nach der ersten Einrichtung brauchst du kein USB-Kabel mehr.
- Die Messwerte liegen nur im Arbeitsspeicher, nichts davon wird in den Flash geschrieben. Nach einem Neustart zeigt das Display `--`, bis Loxone die Werte wieder sendet.

## Was du brauchst

### Hardware

| Teil | Hinweis |
|---|---|
| **ESP32-S3 Display 4,0 Zoll, Modell ES3C40P** | 320 × 480 Pixel, kapazitiver Touchscreen, Hersteller LCDWIKI (Verkaufsname: „ESP32-S3 4.0 Zoll Smart Display“). Das Modell **ES3C40P-NS** ohne Lautsprecher funktioniert ebenfalls. |
| USB-C-Kabel | Muss Daten übertragen können. Manche Ladekabel können das nicht. |
| Computer | Windows, Mac oder Linux |
| WLAN (2,4 GHz) | Der ESP32 kann kein 5-GHz-WLAN. |

Andere Displays funktionieren nicht ohne Änderungen: Die Pinbelegung und der Displaytreiber sind fest für das ES3C40P eingestellt.

### Im Netzwerk

- Ein **Loxone Miniserver**, der Modbus-TCP-Werte schicken kann.
- Ein **LoxBerry** mit dem MQTT Gateway (inklusive MQTT-Broker). Du brauchst seine IP-Adresse sowie Benutzername und Passwort für MQTT.

### Software (alles kostenlos)

- **Arduino IDE 2** (das Programm, mit dem du den Code auf das Display lädst)
- ESP32-Unterstützung für die Arduino IDE (Version 3.2.0)
- Drei Bibliotheken: LovyanGFX, modbus-esp8266, PubSubClient

### Begriffe, falls du sie noch nicht kennst

- **Modbus TCP**: Ein einfaches Protokoll, mit dem Loxone Zahlen in „Register“ des Displays schreibt. Jedes Register ist ein nummerierter Speicherplatz.
- **MQTT**: Ein Nachrichtensystem. Das Display schickt eine kurze Nachricht („Topic“ und Wert), der LoxBerry gibt sie an Loxone weiter.
- **OTA** („over the air“): Software-Update über WLAN statt über Kabel.

---

## Einrichtung Schritt für Schritt

### Schritt 1: Den Code von GitHub herunterladen

Du brauchst kein GitHub-Konto.

1. Öffne die Startseite dieses Projekts auf GitHub (dort, wo du diese Anleitung liest).
2. Klicke oben rechts auf den grünen Knopf **Code** und dann auf **Download ZIP**.
3. Entpacke die ZIP-Datei (Rechtsklick → *Alle extrahieren*).
4. **Wichtig:** Der entpackte Ordner heißt vermutlich `EnergieDisplay-main`. Benenne ihn in **`EnergieDisplay`** um. Die Arduino IDE verlangt, dass der Ordner genauso heißt wie die Datei `EnergieDisplay.ino` darin (ohne `.ino`). Sonst fragt sie beim Öffnen nach, ob sie den Ordner selbst anlegen soll.

### Schritt 2: Arduino IDE installieren

1. Lade die **Arduino IDE 2** von [arduino.cc/en/software](https://www.arduino.cc/en/software) herunter und installiere sie wie jedes andere Programm.
2. Starte sie. Beim ersten Start installiert sie noch ein paar Komponenten nach, bestätige dabei, was sie fragt.

### Schritt 3: ESP32-Unterstützung installieren

1. Öffne in der Arduino IDE **Datei → Voreinstellungen** (Mac: *Arduino IDE → Einstellungen*).
2. Trage im Feld **Zusätzliche Boardverwalter-URLs** diese Adresse ein und bestätige mit OK:
   ```
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```
3. Klicke links auf das Symbol **Boardverwalter** (die Platine) oder wähle *Werkzeuge → Board → Boardverwalter*.
4. Suche nach **esp32** und installiere **„esp32 by Espressif Systems“**. Wähle in der Versionsliste **3.2.0** (die Version, mit der das Projekt entwickelt wurde). Der Download ist groß und dauert einige Minuten.

### Schritt 4: Bibliotheken installieren

1. Öffne links den **Bibliotheksverwalter** (Symbol mit den Büchern) oder *Sketch → Bibliothek einbinden → Bibliotheken verwalten*.
2. Suche nach den folgenden Namen und klicke jeweils auf **Installieren**:

| Suchbegriff | Bibliothek | Autor |
|---|---|---|
| `LovyanGFX` | LovyanGFX | lovyan03 |
| `modbus-esp8266` | modbus-esp8266 | Alexander Emelianov |
| `PubSubClient` | PubSubClient | Nick O'Leary |

Falls die IDE fragt, ob zusätzlich benötigte Bibliotheken installiert werden sollen, wähle *Alle installieren*.

### Schritt 5: Deine Zugangsdaten eintragen (`secrets.h`)

Der Code braucht dein WLAN-Passwort und die MQTT-Zugangsdaten. Diese stehen in einer eigenen Datei, die **nicht** auf GitHub landen darf.

1. Öffne im entpackten Ordner `EnergieDisplay` die Datei **`secrets.h.example`** mit einem Texteditor.
2. Speichere sie als Kopie unter dem Namen **`secrets.h`** im selben Ordner (Windows: achte darauf, dass der Name nicht `secrets.h.txt` wird, die Dateiendungen müssen sichtbar sein).
3. Trage deine Werte ein:

```cpp
const char* WLAN_NAME     = "DEIN_WLAN";            // Name deines WLANs
const char* WLAN_PASSWORT = "DEIN_PASSWORT";        // WLAN-Passwort

const char* MQTT_SERVER   = "192.168.0.10";         // IP-Adresse deines LoxBerry
const int   MQTT_PORT     = 1883;                   // normalerweise unverändert
const char* MQTT_USER     = "loxberry";             // MQTT-Benutzer
const char* MQTT_PASSWORT = "DEIN_MQTT_PASSWORT";   // MQTT-Passwort

#define OTA_PASSWORT "DEIN_OTA_PASSWORT"            // frei wählbar, für spätere Updates
```

Die MQTT-Zugangsdaten findest du in der LoxBerry-Weboberfläche im **MQTT Gateway** unter den Broker-Einstellungen. Das **OTA-Passwort** denkst du dir selbst aus. Du brauchst es später bei Updates.

> **Wichtig:** Lade `secrets.h` niemals ins Internet hoch. Die mitgelieferte `.gitignore` schützt sie, wenn du mit Git arbeitest. Wenn du Dateien über die GitHub-Webseite hochlädst, wähle sie einfach nicht aus.

### Schritt 6: Sketch öffnen und Board einstellen

1. Starte die Arduino IDE und öffne **Datei → Öffnen…** → `EnergieDisplay/EnergieDisplay.ino`. Du siehst nun oben zwei Reiter: `EnergieDisplay.ino` und `secrets.h`.
2. Schließe das Display mit dem USB-Kabel an den Computer an.
3. Wähle unter **Werkzeuge** diese Einstellungen. Die Einträge, die nicht aufgeführt sind, bleiben auf ihrem Standardwert.

| Einstellung | Wert |
|---|---|
| Board | **ESP32S3 Dev Module** |
| Flash Size | **16MB (128Mb)** |
| Partition Scheme | **16M Flash (3MB APP/9.9MB FATFS)** |
| PSRAM | **OPI PSRAM** |
| USB CDC On Boot | **Enabled** (damit der Serielle Monitor funktioniert) |
| Port | Der Anschluss, an dem das Display hängt (Windows: `COM…`, Mac/Linux: `/dev/…`) |

> **Warum das Partition Scheme wichtig ist:** Es muss **zwei** App-Plätze enthalten, sonst funktionieren spätere Updates per WLAN nicht. **„Huge APP (No OTA)“ ist ungeeignet.**
> Der Eintrag **PSRAM: OPI PSRAM** ist ebenfalls nötig, weil das Display ein ganzes Bild im Zusatzspeicher zwischenspeichert. Fehlt er, zeigt das Display beim Start die Meldung „PSRAM fehlt“.

### Schritt 7: Hochladen (erstes Mal per USB)

1. Klicke oben links auf den **Pfeil nach rechts (Hochladen)**.
2. Warte, bis unten „Hochladen abgeschlossen“ erscheint. Das erste Mal dauert das Kompilieren einige Minuten.
3. Das Display startet neu und zeigt die Oberfläche. Mit WLAN-Verbindung erscheint unten rechts die **IP-Adresse**. Schreib sie dir auf.

Falls das Hochladen scheitert, siehe [Fehlersuche](#fehlersuche).

### Schritt 8: Feste IP-Adresse im Router einrichten

Das Display holt sich seine Adresse automatisch vom Router. Damit Loxone es immer findet, **reserviere im Router** diese Adresse für das Display (oft „DHCP-Reservierung“ oder „Feste IP“ genannt). Das Display erkennst du in der Geräteliste des Routers am Namen `energiedisplay` bzw. an der Adresse, die unten am Display steht.

---

## Loxone einrichten

### Werte ans Display senden (Modbus TCP)

In **Loxone Config**:

1. Lege einen **Modbus-Server** an mit der **IP-Adresse des Displays**, **Port 502** und **Geräte-ID (Slave-ID) 1**.
2. Lege für jedes Register einen **Modbus-Befehl** an, der den Wert schreibt: Funktion **„Holding-Register schreiben“** (Funktionscode 6), Datentyp **INT16 mit Vorzeichen (signed)**.
3. Verbinde die Befehle mit deinen Messwerten.

| Register | Bedeutung | Einheit / Format |
|---|---|---|
| 0 | PV-Erzeugung | kW × 100 (6,40 kW → `640`) |
| 1 | Netz | kW × 100, **positiv = Bezug**, **negativ = Einspeisung** |
| 2 | Speicher | kW × 100, **positiv = Laden**, **negativ = Entladen** |
| 3 | Verbrauch | kW × 100 |
| 4 | Speicherstand | Prozent, 0 bis 100 |
| 5 | Lebenszeichen *(optional)* | wechselt z. B. alle 30 s zwischen 0 und 1 |
| 6 | Modus *Max Power* aktiv | `1` = aktiv, `0` = nicht aktiv |
| 7 | Modus *Normal* aktiv | `1` = aktiv, `0` = nicht aktiv |
| 8 | Modus *Überschuss* aktiv | `1` = aktiv, `0` = nicht aktiv |

**Tipps:**

- **Zehntel-kW:** Der Wert wird mit 100 multipliziert übertragen (Loxone: Faktor/Korrektur `100`). Das Display rechnet ihn zurück und zeigt zwei Nachkommastellen.
- **Vorzeichen:** Der Datentyp muss **signed** sein. Bei *unsigned* kommen negative Werte als riesige Zahlen (ca. 65 000) an.
- **Adresszählung:** Die Registernummern fangen bei **0** an. Kommen die Werte bei dir um eins verschoben an, passe die Adresse in Loxone um 1 an.
- **Takt:** Das Display zeigt **Striche (`--`)**, wenn länger als **90 Sekunden** gar kein Wert mehr ankommt. Es genügt, wenn irgendein Register regelmäßig geschrieben wird (z. B. der Netzwert im Sekundentakt). Register 5 ist daher nicht zwingend.
- **Langsame Werte:** Speicherstand und Modus ändern sich selten. Sende sie zusätzlich in einem langsamen Takt (z. B. alle 80 Sekunden), damit sie nach einem Neustart des Displays wieder erscheinen.
- **Modi:** Wechselt der Modus, setze das Register des neuen Modus auf `1` und das des alten auf `0`, sonst leuchten zwei Tasten gleichzeitig.

### Befehle vom Display empfangen (MQTT)

Die Tasten senden beim Antippen für ca. eine halbe Sekunde eine **`1`**, danach wieder eine **`0`**.

| Taste | MQTT-Topic |
|---|---|
| Max Power | `garage/energie/maxpower` |
| Normal | `garage/energie/normal` |
| Überschuss | `garage/energie/ueberschuss` |
| Garagentor | `garage/energie/garagentor` |

Im **LoxBerry MQTT Gateway** abonnierst du dafür das Topic **`garage/#`**. Das Gateway gibt die Nachrichten an Loxone weiter, üblicherweise erscheinen die Topics dort mit Unterstrichen statt Schrägstrichen (z. B. `garage_energie_garagentor`). Verwende in Loxone die Eingänge und reagiere nur auf den Wechsel von `0` auf `1`. Die `0` darf nichts auslösen.

---

## Bedienung

- **Hauptseite:** Zeigt die vier Kacheln. Ein Tipp auf **Garagentor** löst den Befehl sofort aus; der Button leuchtet kurz gelb und meldet „gesendet“. Ein Tipp auf die **Menüleiste** (drei Striche) öffnet das Menü.
- **Menü:** Drei große Tasten für die Modi. Der **aktive Modus** (laut Loxone) ist farbig gefüllt und trägt den Zusatz „aktiv“. Ein gerade angetippter Button bekommt kurz einen weißen Rahmen. Mit **< Zurück** (oben links) kommst du zurück zur Hauptseite. Nach 30 Sekunden ohne Berührung geschieht das von selbst.
- **Meldung „MQTT nicht verbunden“** am Button heißt: Der Befehl wurde **nicht** gesendet, weil keine Verbindung zum LoxBerry besteht. Tippe erneut, sobald der MQTT-Punkt oben grün ist.
- **„gesendet“** bedeutet, dass der Befehl ans Netzwerk übergeben wurde. Es ist keine Bestätigung von Loxone.

> **Sicherheit beim Garagentor:** Ein versehentliches Antippen bewegt das Tor sofort. Wenn dich das stört, lässt sich der Button so ändern, dass man ihn eine Sekunde halten muss.

---

## Updates ohne Kabel (OTA)

Nach dem ersten Upload per USB kannst du neue Versionen über das WLAN laden:

1. Das Display und dein Computer müssen im **selben Netzwerk** sein.
2. Öffne in der Arduino IDE **Werkzeuge → Port**. Unter **Netzwerkports** erscheint **`energiedisplay`** mit der IP-Adresse.
3. Wähle ihn aus und klicke auf **Hochladen**. Die IDE fragt nach dem **OTA-Passwort** aus der `secrets.h`.
4. Auf dem Display erscheint „Update läuft“ mit einem Fortschrittsbalken. Danach startet es neu.

Falls der Netzwerkport nicht erscheint: Die Firewall oder der Router blockiert eventuell die Namenssuche (mDNS). Das Hochladen per USB-Kabel funktioniert dann weiterhin.

---

## Anpassen

Die Einstellungen stehen oben in `EnergieDisplay.ino` und sind mit Kommentaren versehen.

| Was | Wo | Beispiel |
|---|---|---|
| Schwelle für die Netzfarbe | `NETZ_SCHWELLE` | `20` = 200 W (Einheit: kW × 100) |
| Zeit bis „keine Daten“ (Striche) | `DATEN_TIMEOUT_MS` | `90000` = 90 s |
| Dauer der „1“ beim Antippen | `PULS_MS` | `500` = 0,5 s |
| Menü schließt sich selbst nach | `MENUE_ZURUECK_MS` | `30000` = 30 s |
| MQTT-Topics | `TOPIC_BUTTON` | siehe Tabelle oben |
| Netzwerkname für Updates | `OTA_HOSTNAME` | `energiedisplay` |
| Helligkeit | `lcd.setBrightness(200)` in `setup()` | 0 bis 255 |
| Bild auf dem Kopf (Display gedreht montiert) | `lcd.setRotation(0)` in `setup()` | auf `2` ändern |
| Farben wirken negativ | `c.invert = true` in der Klasse `LGFX` | auf `false` ändern |
| Rot und Blau vertauscht | `c.rgb_order = false` in der Klasse `LGFX` | auf `true` ändern |

Weitere Ideen und Hinweise zum Erweitern (z. B. ein zusätzlicher Messwert oder Button) stehen als Kommentare im Code.

---

## Fehlersuche

| Problem | Lösung |
|---|---|
| **Arduino IDE findet keinen Port / Hochladen schlägt fehl** | Anderes USB-Kabel probieren (es muss Daten übertragen können). Anderen USB-Anschluss versuchen. Hilft das nicht, die **BOOT**-Taste am Display gedrückt halten, das Kabel einstecken und erst dann loslassen, danach erneut hochladen. |
| **Fehlermeldung „OTA_PASSWORT fehlt in secrets.h“** | Dein `secrets.h` ist älter als diese Version. Füge die Zeile `#define OTA_PASSWORT "…"` hinzu (siehe `secrets.h.example`). |
| **Fehler „secrets.h: No such file or directory“** | Die Datei fehlt oder heißt anders (z. B. `secrets.h.txt`). Siehe Schritt 5. |
| **Display bleibt schwarz** | Die Stromversorgung prüfen. Sieh in den Seriellen Monitor (Werkzeuge → Serieller Monitor, 115200 Baud). |
| **„PSRAM fehlt“ auf dem Display** | Werkzeuge → **PSRAM → OPI PSRAM** einstellen und neu hochladen. |
| **Farben falsch (negativ, Rot/Blau vertauscht)** | Siehe Tabelle „Anpassen“. |
| **Berührung wirkt am falschen Ort** | Die Drehung `lcd.setRotation(…)` und die Touch-Einstellungen prüfen. Beim Muster ES3C40P sollte alles mit den Standardwerten passen. |
| **Statt Werten stehen überall `--`** | Es kommen keine Modbus-Daten an. Prüfe in Loxone die IP-Adresse des Displays (steht unten am Display), Port 502 und Geräte-ID 1. Das Display wartet maximal 90 Sekunden auf neue Werte. |
| **Werte falsch, negative Zahlen als riesige Beträge** | In Loxone den Datentyp **signed INT16** verwenden. |
| **MQTT-Punkt bleibt rot** | Prüfe IP, Benutzer und Passwort des LoxBerry in `secrets.h` und ob der MQTT-Broker läuft. Das Display verbindet sich alle 5 Sekunden neu. |
| **WLAN-Punkt bleibt rot** | Name und Passwort prüfen, nur **2,4 GHz** möglich. Bei Verbindungsabbruch verbindet sich das Display nach 20 Sekunden aktiv neu. |
| **Uhrzeit fehlt** | Das Display braucht Internet für die Uhrzeit (NTP). Wird nach der WLAN-Verbindung automatisch alle 15 Sekunden erneut versucht. |
| **Geisterbilder / Schatten nach dem Umschalten** | Bei Kälte reagieren die Flüssigkristalle langsamer. Das Display etwas wärmer platzieren. |

---

## Technische Details

**Hardware:** ESP32-S3 (240 MHz, WLAN + Bluetooth), Display ST7796S 320 × 480 per SPI, Touch FT6336U per I2C.

**Pinbelegung** (fest im Code, laut LCDWIKI-Unterlagen):

| Funktion | Pin |
|---|---|
| Display SPI: CS / DC / SCK / MOSI / MISO | 10 / 46 / 12 / 11 / 13 |
| Hintergrundbeleuchtung | 45 |
| Touch: SDA / SCL / RST / INT | 16 / 15 / 18 / 17 |

**Software:**

- Zeichnen in einen Puffer im PSRAM, der am Stück an das Display übertragen wird (flimmerfrei), höchstens 2× pro Sekunde.
- Zwei Aufgaben: Die Hauptschleife (`loop`) bedient Modbus, Touch und Anzeige. Ein eigener Task (`netzTask`, Kern 0) kümmert sich um WLAN, Uhrzeit (NTP), MQTT und OTA. So friert die Anzeige bei Netzproblemen nicht ein.
- Uhrzeit per NTP (`pool.ntp.org`), Zeitzone Mitteleuropa mit Sommerzeit.
- Modbus-Slave über die Bibliothek *modbus-esp8266*, MQTT über *PubSubClient*, Grafik über *LovyanGFX*.

**Dateien:**

| Datei | Inhalt |
|---|---|
| `EnergieDisplay.ino` | Der gesamte Code, ausführlich kommentiert |
| `secrets.h.example` | Vorlage für deine Zugangsdaten |
| `.gitignore` | Verhindert, dass `secrets.h` versehentlich hochgeladen wird |
| `docs/vorschau.png` | Vorschaubild |

---

*Hinweis: Die Software wird ohne Gewähr bereitgestellt. Das Modbus-Protokoll hat keine Passwortabsicherung, betreibe das Display daher nur im eigenen, geschützten Heimnetz.*
