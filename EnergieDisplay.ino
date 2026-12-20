/*
  Energie-Display Garage - ES3C40P (ESP32-S3, 320x480, ST7796S + FT6336U)

  Zweck: zeigt PV, Netz, Speicher und Verbrauch an und bietet drei Buttons
  (Max Power / Normal / Ueberschuss) sowie einen fuer das Garagentor.

  Datenfluss:
    Loxone -> ESP32    : Modbus TCP (Port 502), Holding-Register 0..8
    ESP32  -> Loxberry : MQTT (nur die Buttons, Impuls "1" dann "0")

  Register (16 Bit mit Vorzeichen):
    0 PV          kW * 100
    1 Netz        kW * 100   (+ Bezug, - Einspeisung)
    2 Speicher    kW * 100   (+ Laden, - Entladen)
    3 Verbrauch   kW * 100
    4 Ladestand   %
    5 Lebenszeichen (Loxone wechselt alle 30 s zwischen 0 und 1)
    6 Modus Max Power aktiv   (1 = aktiv, 0 = nicht aktiv)
    7 Modus Normal aktiv      (1 = aktiv, 0 = nicht aktiv)
    8 Modus Ueberschuss aktiv (1 = aktiv, 0 = nicht aktiv)

  Aufteilung auf die zwei Kerne:
    loop()     Modbus, Touch, Zeichnen
    netzTask() WLAN, Uhrzeit (NTP), MQTT  (auf Kern 0, damit ein haengender
               Verbindungsaufbau die Anzeige nicht einfriert)

  Werte liegen ausschliesslich im RAM.

  Updates ueber WLAN (OTA): In der Arduino IDE erscheint das Display unter
  Werkzeuge > Port als Netzwerkport "energiedisplay". Das Passwort steht in
  secrets.h (OTA_PASSWORT). Voraussetzung: Partitionsschema mit zwei App-Plaetzen
  (z. B. "16M Flash (3MB APP/9.9MB FATFS)", NICHT "Huge APP"). Der erste
  OTA-faehige Stand muss per USB
  aufgespielt werden.

  Bibliotheken (Arduino Bibliotheksverwalter):
    - LovyanGFX           (lovyan03)
    - modbus-esp8266      (Alexander Emelianov)
    - PubSubClient        (Nick O'Leary)
*/

// ---------------- Bibliotheken ----------------
#include <WiFi.h>
#include <ModbusIP_ESP8266.h>
#include <PubSubClient.h>
#include <LovyanGFX.hpp>
#include <time.h>
#include <ArduinoOTA.h>      // Firmware-Update ueber WLAN

#include "secrets.h"   // WLAN- und MQTT-Zugangsdaten

#ifndef OTA_PASSWORT
#error "OTA_PASSWORT fehlt in secrets.h (siehe secrets.h.example)"
#endif

// ---------------- Einstellungen ----------------
// Name des Displays im Netzwerk (Anzeige als Port in der Arduino IDE).
const char* OTA_HOSTNAME = "energiedisplay";

// MQTT-Topics der Buttons. 0..2 = Reihenfolge im Menue (oben -> unten), muss zu
// namen[] und farben[] in zeichneMenue() passen. 3 = Garagentor (Hauptseite).
enum { T_GARAGE = 3, T_ANZAHL = 4 };
const char* TOPIC_BUTTON[T_ANZAHL] = {
  "garage/energie/maxpower",
  "garage/energie/normal",
  "garage/energie/ueberschuss",
  "garage/energie/garagentor"
};

// Zeiten in Millisekunden, hier gefahrlos anpassbar.
// DATEN_TIMEOUT_MS muss deutlich groesser sein als der Takt des Lebenszeichens.
// Netz wird erst ab dieser Leistung rot (Bezug) bzw. gruen (Einspeisung).
// Einheit wie das Register: kW * 100, also 20 = 200 W. Darunter bleibt die
// Kachel weiss ("Netz"), damit das Pendeln des Speichers um 0 nicht flackert.
const int NETZ_SCHWELLE = 20;

const uint32_t DATEN_TIMEOUT_MS = 90000;   // ohne Modbus-Daten -> Striche
const uint32_t PULS_MS          = 500;     // Dauer der "1" beim Button
const uint32_t MENUE_ZURUECK_MS = 30000;   // Untermenue schliesst sich selbst

// ---------------- Display (Pins laut LCDWIKI ES3C40P) ----------------
// Beschreibt die Hardware fuer LovyanGFX: SPI-Bus, Displaytreiber, Hintergrund-
// beleuchtung (PWM) und kapazitiver Touch (I2C). Aendern muss man hier nur etwas
// bei einem anderen Board oder bei falschen Farben.
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7796 panel;
  lgfx::Bus_SPI      bus;
  lgfx::Light_PWM    licht;
  lgfx::Touch_FT5x06 touch;
public:
  LGFX() {
    {
      // SPI-Bus zum Display. Bei Bildfehlern freq_write senken (z. B. 27000000).
      auto c = bus.config();
      c.spi_host    = SPI2_HOST;
      c.spi_mode    = 0;
      c.freq_write  = 40000000;
      c.freq_read   = 16000000;
      c.spi_3wire   = false;
      c.use_lock    = true;
      c.dma_channel = SPI_DMA_CH_AUTO;
      c.pin_sclk    = 12;
      c.pin_mosi    = 11;
      c.pin_miso    = 13;
      c.pin_dc      = 46;
      bus.config(c);
      panel.setBus(&bus);
    }
    {
      // Panel: Aufloesung im Hochformat und Farbdarstellung.
      auto c = panel.config();
      c.pin_cs       = 10;
      c.pin_rst      = -1;      // haengt am Reset des ESP32
      c.pin_busy     = -1;
      c.panel_width  = 320;
      c.panel_height = 480;
      c.readable     = false;
      c.invert       = true;    // Farben negativ? -> false
      c.rgb_order    = false;   // Rot/Blau vertauscht? -> true
      c.bus_shared   = false;
      panel.config(c);
    }
    {
      // Hintergrundbeleuchtung; die Helligkeit wird in setup() gesetzt.
      auto c = licht.config();
      c.pin_bl      = 45;
      c.invert      = false;
      c.freq        = 5000;
      c.pwm_channel = 7;
      licht.config(c);
      panel.setLight(&licht);
    }
    {
      // Touch-Controller (FT6336U, kompatibel zum FT5x06-Treiber).
      auto c = touch.config();
      c.x_min = 0;   c.x_max = 319;
      c.y_min = 0;   c.y_max = 479;
      c.pin_int  = 17;
      c.pin_rst  = 18;
      c.pin_sda  = 16;
      c.pin_scl  = 15;
      c.i2c_port = 0;
      c.i2c_addr = 0x38;
      c.freq     = 400000;
      c.bus_shared      = false;
      c.offset_rotation = 0;
      touch.config(c);
      panel.setTouch(&touch);
    }
    setPanel(&panel);
  }
};

// lcd = echtes Display, bild = unsichtbare Leinwand, die am Stueck uebertragen wird.
LGFX lcd;
LGFX_Sprite bild(&lcd);      // Zeichenpuffer im PSRAM -> kein Flackern

// ---------------- Modbus ----------------
// Loxone ist Modbus-Master und schreibt, der ESP32 ist Slave und haelt die Register.
// Neuer Wert: hier vor R_ANZAHL eintragen, in Loxone einen Aktor anlegen und in
// zeichneHaupt() anzeigen. R_ANZAHL bleibt immer der letzte Eintrag.
enum { R_PV, R_NETZ, R_SPEICHER, R_VERBRAUCH, R_SOC, R_LEBEN,
       R_MODUS0, R_MODUS1, R_MODUS2,      // Modus-Rueckmeldungen, Reihenfolge wie im Menue
       R_ANZAHL };
ModbusIP mb;
// empfangen[]: wurde das Register seit dem Start beschrieben? (sonst "--" statt 0)
// letzteDaten / jeDaten: Zeitpunkt des letzten Schreibzugriffs fuer den Timeout.
bool     empfangen[R_ANZAHL] = {false};
uint32_t letzteDaten = 0;
bool     jeDaten = false;

// Callback der Modbus-Bibliothek bei jedem Schreibzugriff. Jeder Zugriff (egal
// welches Register) gilt als Lebenszeichen. Der Rueckgabewert wird gespeichert,
// hier koennte man also Werte pruefen oder umrechnen.
uint16_t beiSchreiben(TRegister* reg, uint16_t wert) {
  uint16_t nr = reg->address.address;
  if (nr < R_ANZAHL) empfangen[nr] = true;
  letzteDaten = millis();
  jeDaten = true;
  return wert;
}

// ---------------- Netzwerk (eigener Task, blockiert die Anzeige nie) ----
// buttonQueue uebergibt Tastendruecke von loop() an netzTask(), damit nur ein Task
// den MQTT-Client benutzt. mqttOk wird fuer die Statusanzeige gelesen.
WiFiClient netz;
PubSubClient mqtt(netz);
QueueHandle_t buttonQueue;
volatile bool mqttOk = false;
volatile int  otaProzent = -1;   // -1 = kein Update; 0..100 = Fortschritt (Overlay)

// Endlosschleife (alle 20 ms): WLAN ueberwachen, Uhrzeit holen, MQTT verbinden,
// Button-Impulse senden.
// Ausbaumoeglichkeit: MQTT-Themen abonnieren (mqtt.subscribe + mqtt.setCallback),
// z. B. um den in Loxone aktiven Modus am Button anzuzeigen.
void netzTask(void*) {
  // ausUm[i]: wann beim Button i die "0" faellig ist (0 = kein Impuls offen).
  uint32_t wlanWegSeit = millis(), letzterMqttVersuch = 0, letzterNtp = 0;
  uint32_t ausUm[T_ANZAHL] = {0};

  mqtt.setServer(MQTT_SERVER, MQTT_PORT);
  mqtt.setSocketTimeout(3);

  // OTA: Der Upload laeuft innerhalb von ArduinoOTA.handle() in diesem Task.
  // Der Fortschritt wird nur in otaProzent abgelegt, gezeichnet wird in zeichne().
  bool otaGestartet = false;
  ArduinoOTA.setHostname(OTA_HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASSWORT);
  ArduinoOTA.onStart([]() { otaProzent = 0; });
  ArduinoOTA.onProgress([](unsigned int fertig, unsigned int gesamt) {
    otaProzent = gesamt ? (int)((uint64_t)fertig * 100 / gesamt) : 0;
  });
  ArduinoOTA.onEnd([]() { otaProzent = 100; });
  ArduinoOTA.onError([](ota_error_t) { otaProzent = -1; });

  for (;;) {
    uint32_t jetzt = millis();

    // --- WLAN: nach 20 s ohne Verbindung aktiv neu verbinden ---
    if (WiFi.status() != WL_CONNECTED) {
      mqttOk = false;
      if (jetzt - wlanWegSeit > 20000) {      // haengende Verbindung loesen
        WiFi.disconnect();
        WiFi.begin(WLAN_NAME, WLAN_PASSWORT);
        wlanWegSeit = jetzt;
      }
    } else {
      wlanWegSeit = jetzt;

      // OTA erst starten, wenn das WLAN steht; handle() wartet auf einen Upload.
      if (!otaGestartet) { ArduinoOTA.begin(); otaGestartet = true; }
      ArduinoOTA.handle();

      // NTP: bis zum Erfolg alle 15 s, danach alle 4 Stunden
      bool zeitOk = time(nullptr) > 1700000000;
      uint32_t abstand = zeitOk ? 4UL * 3600UL * 1000UL : 15000UL;
      if (letzterNtp == 0 || jetzt - letzterNtp > abstand) {
        configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.nist.gov");
        letzterNtp = jetzt;
      }

      // --- MQTT: hoechstens alle 5 s ein neuer Verbindungsversuch ---
      if (!mqtt.connected() && (letzterMqttVersuch == 0 || jetzt - letzterMqttVersuch > 5000)) {
        letzterMqttVersuch = jetzt;
        String id = "energie-display-" + String((uint32_t)ESP.getEfuseMac(), HEX);
        if (mqtt.connect(id.c_str(), MQTT_USER, MQTT_PASSWORT)) {
          for (int i = 0; i < T_ANZAHL; i++) mqtt.publish(TOPIC_BUTTON[i], "0");  // nichts bleibt auf 1
        }
      }
      mqtt.loop();
      mqttOk = mqtt.connected();
    }

    // --- Buttons: "1" senden und die "0" nach PULS_MS vormerken (ohne delay) ---
    uint8_t taste;
    while (xQueueReceive(buttonQueue, &taste, 0) == pdTRUE) {
      if (mqttOk && mqtt.publish(TOPIC_BUTTON[taste], "1")) ausUm[taste] = millis() + PULS_MS;
    }
    for (int i = 0; i < T_ANZAHL; i++) {
      if (ausUm[i] && (int32_t)(millis() - ausUm[i]) >= 0) {
        if (mqttOk) mqtt.publish(TOPIC_BUTTON[i], "0");
        ausUm[i] = 0;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

// ---------------- Oberflaeche ----------------
// Farben als 0xRRGGBB. Hier laesst sich das Aussehen zentral aendern.
constexpr uint32_t SCHWARZ = 0x000000u, KACHEL = 0x1C232Bu, WEISS = 0xFFFFFFu,
                   GRAU = 0x8A949Eu, GELB = 0xFFC42Eu, GRUEN = 0x3DD68Cu,
                   ROT = 0xFF5C5Cu, BLAU = 0x3FA9F5u;

// Zustand der Bedienoberflaeche: aktive Seite und Rueckmeldung zum Tastendruck.
bool menue = false;
int  gedrueckt = -1;              // zuletzt gedrueckter Button
bool gesendet = false;
uint32_t gedruecktUm = 0, letzteBeruehrung = 0;

// Hilfsfunktion: Text an (x, y) zeichnen; datum bestimmt, welcher Punkt das ist.
void text(const char* s, int x, int y, const lgfx::IFont* font, uint32_t farbe,
          textdatum_t datum = textdatum_t::middle_center) {
  bild.setFont(font);
  bild.setTextColor(farbe);
  bild.setTextDatum(datum);
  bild.drawString(s, x, y);
}

// Gueltigkeit und Zugriff: angezeigt wird nur, was empfangen wurde und nicht
// veraltet ist. wert() deutet das Register als Zahl mit Vorzeichen.
bool datenFrisch() { return jeDaten && millis() - letzteDaten < DATEN_TIMEOUT_MS; }
bool gueltig(int r) { return datenFrisch() && empfangen[r]; }
int  wert(int r)    { return (int16_t)mb.Hreg(r); }

// Register -> Anzeigetext mit Komma. Das Vorzeichen faellt weg, die Richtung
// zeigt die jeweilige Kachel als Wort (Bezug, laedt usw.).
String kw(int r) {                       // Register = kW * 100
  if (!gueltig(r)) return "--";
  String s = String(abs(wert(r)) / 100.0f, 2);
  s.replace('.', ',');
  return s;
}

// Verbindungsstatus rechts oben (gruen = verbunden, rot = getrennt).
void statusZeile() {
  bool wlan = WiFi.status() == WL_CONNECTED;
  bild.fillCircle(198, 15, 5, wlan ? GRUEN : ROT);
  text("WLAN", 208, 15, &fonts::efontJA_16, GRAU, textdatum_t::middle_left);
  bild.fillCircle(260, 15, 5, mqttOk ? GRUEN : ROT);
  text("MQTT", 270, 15, &fonts::efontJA_16, GRAU, textdatum_t::middle_left);
}

// Symbole aus Grundformen, (x, y) ist jeweils die Mitte.
void symbolSonne(int x, int y) {
  bild.fillCircle(x, y, 9, GELB);
  for (int i = 0; i < 8; i++) {
    float a = i * PI / 4;
    bild.drawWideLine(x + cos(a) * 13, y + sin(a) * 13, x + cos(a) * 19, y + sin(a) * 19, 1.5f, GELB);
  }
}
void symbolMast(int x, int y, uint32_t f) {
  bild.drawWideLine(x, y - 18, x - 12, y + 18, 1.5f, f);
  bild.drawWideLine(x, y - 18, x + 12, y + 18, 1.5f, f);
  bild.drawWideLine(x - 14, y - 8, x + 14, y - 8, 1.5f, f);
  bild.drawWideLine(x - 8, y + 6, x + 8, y + 6, 1.5f, f);
}
void symbolHaus(int x, int y) {
  bild.fillTriangle(x - 20, y - 2, x, y - 19, x + 20, y - 2, WEISS);
  bild.fillRect(x - 14, y - 2, 28, 20, WEISS);
  bild.fillRect(x - 4, y + 6, 8, 12, KACHEL);
}

// Inhalt einer Kachel: grosser Wert, Einheit, Name. (x, y) = linke obere Ecke.
void leistungsKachel(int x, int y, const String& v, const char* name, uint32_t farbe) {
  text(v.c_str(), x + 75, y + 74, &fonts::FreeSansBold24pt7b, farbe);
  text("kW", x + 75, y + 106, &fonts::efontJA_16, GRAU);
  text(name, x + 75, y + 139, &fonts::efontJA_24, GRAU);
}

// Hauptseite: Kopfzeile, vier Kacheln im 2x2-Raster, Garagentor-Button und unten
// die Menueleiste mit IP.
// Weitere Ideen: PV-Ueberschuss farblich hervorheben, Tagesertrag anzeigen.
void zeichneHaupt() {
  // Datum und Uhrzeit
  time_t t = time(nullptr);
  char zeit[32] = "--.--.  --:--";
  if (t > 1700000000) {
    struct tm tm; localtime_r(&t, &tm);
    const char* tage[] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
    snprintf(zeit, sizeof(zeit), "%s %02d.%02d.  %02d:%02d",
             tage[tm.tm_wday], tm.tm_mday, tm.tm_mon + 1, tm.tm_hour, tm.tm_min);
  }
  text(zeit, 8, 15, &fonts::efontJA_16, GRAU, textdatum_t::middle_left);
  statusZeile();

  // Raster: linke/rechte Spalte, obere/untere Reihe, Kachelgroesse.
  const int X1 = 6, X2 = 163, Y1 = 30, Y2 = 198, W = 151, H = 162;
  bild.fillRoundRect(X1, Y1, W, H, 10, KACHEL);
  bild.fillRoundRect(X2, Y1, W, H, 10, KACHEL);
  bild.fillRoundRect(X1, Y2, W, H, 10, KACHEL);
  bild.fillRoundRect(X2, Y2, W, H, 10, KACHEL);

  // PV
  symbolSonne(X1 + 75, Y1 + 28);
  leistungsKachel(X1, Y1, kw(R_PV), "PV", WEISS);

  // Netz: + Bezug, - Einspeisung; innerhalb von +/-NETZ_SCHWELLE neutral weiss
  int n = gueltig(R_NETZ) ? wert(R_NETZ) : 0;
  bool bezug = n > NETZ_SCHWELLE, einsp = n < -NETZ_SCHWELLE;
  uint32_t nf = bezug ? ROT : (einsp ? GRUEN : WEISS);
  symbolMast(X2 + 75, Y1 + 28, nf);
  leistungsKachel(X2, Y1, kw(R_NETZ), bezug ? "Bezug" : (einsp ? "Einspeisung" : "Netz"), nf);

  // Speicher: Stand gross, Leistung darunter
  String soc = "--";
  int p = 0;
  if (gueltig(R_SOC)) { p = constrain(wert(R_SOC), 0, 100); soc = String(p) + " %"; }
  text("Speicher", X1 + 75, Y2 + 18, &fonts::efontJA_24, GRAU);
  text(soc.c_str(), X1 + 75, Y2 + 56, &fonts::FreeSansBold24pt7b, WEISS);
  bild.drawRoundRect(X1 + 15, Y2 + 82, 120, 16, 4, GRAU);
  if (p > 0) bild.fillRoundRect(X1 + 17, Y2 + 84, max(4, 116 * p / 100), 12, 3, p <= 15 ? ROT : BLAU);
  // Totband von +/-0,04 kW, damit die Anzeige bei Ruhe nicht hin und her springt.
  int s = gueltig(R_SPEICHER) ? wert(R_SPEICHER) : 0;
  const char* wie = !gueltig(R_SPEICHER) ? "Leistung" : (s > 4 ? "lädt" : (s < -4 ? "entlädt" : "bereit"));
  text(wie, X1 + 75, Y2 + 114, &fonts::efontJA_16, GRAU);
  String sl = kw(R_SPEICHER) + " kW";
  text(sl.c_str(), X1 + 75, Y2 + 141, &fonts::efontJA_24_b, WEISS);

  // Verbrauch
  symbolHaus(X2 + 75, Y2 + 28);
  leistungsKachel(X2, Y2, kw(R_VERBRAUCH), "Verbrauch", WEISS);

  // Garagentor-Button (y 366..418). Leuchtet nach dem Antippen kurz auf.
  bool tor = gedrueckt == T_GARAGE;
  bild.fillRoundRect(6, 366, 308, 52, 10, tor ? GELB : KACHEL);
  bild.drawRoundRect(6, 366, 308, 52, 10, GELB);
  text(!tor ? "Garagentor" : (gesendet ? "gesendet" : "MQTT nicht verbunden"), 160, 392,
       &fonts::efontJA_24_b, tor ? SCHWARZ : WEISS);

  // Menueleiste (Touch-Bereich siehe touchPruefen).
  bild.fillRoundRect(6, 424, 308, 50, 10, KACHEL);
  for (int i = 0; i < 3; i++) bild.fillRect(108, 441 + i * 7, 20, 3, WEISS);   // drei Striche
  text("Menü", 160, 449, &fonts::efontJA_24_b, WEISS);
  if (WiFi.status() == WL_CONNECTED)    // IP = Adresse fuer Loxone
    text(WiFi.localIP().toString().c_str(), 306, 449, &fonts::efontJA_16, GRAU,
         textdatum_t::middle_right);
}

// Untermenue: Zurueck-Feld und drei grosse Buttons. Der aktive Modus (laut Loxone)
// ist in seiner Farbe gefuellt; ein gerade angetippter Button bekommt kurz einen
// weissen Rahmen und meldet, ob der Befehl abgesetzt werden konnte
// ("gesendet" ist keine Bestaetigung von Loxone).
// Fuer einen weiteren Menue-Button: TOPIC_BUTTON, T_GARAGE, T_ANZAHL, namen,
// farben, die Schleife mit "3", die Hoehen (130/140) und den Touch-Bereich anpassen.
void zeichneMenue() {
  bild.fillRoundRect(6, 4, 110, 40, 8, KACHEL);
  text("< Zurück", 61, 24, &fonts::efontJA_16, WEISS);
  statusZeile();

  const char* namen[3] = {"Max Power", "Normal", "Überschuss"};
  const uint32_t farben[3] = {ROT, BLAU, GRUEN};
  for (int i = 0; i < 3; i++) {
    int y = 56 + i * 140;
    // Modus aktiv = Rueckmeldung von Loxone (Register R_MODUS0..2 == 1):
    // Button komplett in seiner Farbe. Ohne frische Daten gilt kein Modus als aktiv.
    bool modus = gueltig(R_MODUS0 + i) && wert(R_MODUS0 + i) == 1;
    // gedrueckt = Antippen gerade eben: weisser Rahmen und Status als Rueckmeldung.
    bool druck = gedrueckt == i;
    bild.fillRoundRect(6, y, 308, 130, 14, modus ? farben[i] : KACHEL);
    bild.fillRoundRect(20, y + 25, 10, 80, 4, modus ? WEISS : farben[i]);
    if (druck) {
      bild.drawRoundRect(6, y, 308, 130, 14, WEISS);
      bild.drawRoundRect(7, y + 1, 306, 128, 13, WEISS);
    }
    uint32_t schrift = modus ? SCHWARZ : WEISS;
    bild.setTextSize(1.5f);      // efont kennt Umlaute
    text(namen[i], 170, y + 55, &fonts::efontJA_24_b, schrift);
    bild.setTextSize(1);
    if (druck) text(gesendet ? "gesendet" : "MQTT nicht verbunden", 170, y + 100,
                    &fonts::efontJA_16, schrift);
    else if (modus) text("aktiv", 170, y + 100, &fonts::efontJA_16, schrift);
  }
}

// Aktive Seite in den Puffer zeichnen und dann flimmerfrei ausgeben.
void zeichne() {
  bild.fillScreen(SCHWARZ);
  if (menue) zeichneMenue(); else zeichneHaupt();

  // Waehrend eines Updates: Fortschrittsanzeige ueber allem.
  int ota = otaProzent;
  if (ota >= 0) {
    bild.fillRoundRect(20, 190, 280, 110, 12, KACHEL);
    bild.drawRoundRect(20, 190, 280, 110, 12, GELB);
    text("Update läuft", 160, 222, &fonts::efontJA_24_b, WEISS);
    bild.drawRoundRect(40, 250, 240, 18, 4, GRAU);
    bild.fillRoundRect(42, 252, max(4, 236 * ota / 100), 14, 3, GELB);
    String proz = String(ota) + " %";
    text(proz.c_str(), 160, 284, &fonts::efontJA_16, GRAU);
  }
  bild.pushSprite(0, 0);
}

// Button-Druck merken (Rueckmeldung) und an den Netz-Task uebergeben.
// Ohne Verbindung nichts vormerken, sonst schaltet es spaeter unerwartet.
void tasteSenden(uint8_t i) {
  gedrueckt = i;
  gedruecktUm = millis();
  gesendet = mqttOk && xQueueSend(buttonQueue, &i, 0) == pdTRUE;
}

// Wertet nur den Beginn einer Beruehrung aus (Festhalten loest nicht mehrfach aus).
// Die Koordinaten muessen zu den gezeichneten Flaechen passen.
void touchPruefen() {
  static bool warBeruehrt = false;
  static uint32_t zuletztBeruehrt = 0;
  int32_t x, y;
  bool beruehrt = lcd.getTouch(&x, &y);
  if (beruehrt) {
    // nur die neue Beruehrung zaehlt (kurze Aussetzer werden ignoriert)
    if (!warBeruehrt && millis() - zuletztBeruehrt > 150) {
      letzteBeruehrung = millis();
      if (!menue) {
        if (y >= 421) menue = true;
        else if (y >= 363) tasteSenden(T_GARAGE);
      } else if (y < 50 && x < 130) {
        menue = false;
      } else if (y >= 56 && y < 56 + 3 * 140) {
        tasteSenden((y - 56) / 140);
      }
      zeichne();
    }
    zuletztBeruehrt = millis();
  }
  warBeruehrt = beruehrt;
}

// ---------------- Setup / Loop ----------------
// Einmalig beim Start: Display, Zeichenpuffer, WLAN, Modbus-Server, Netz-Task.
void setup() {
  Serial.begin(115200);

  lcd.init();
  lcd.setRotation(0);          // Hochformat; 2 = um 180 Grad gedreht
  lcd.setBrightness(200);

  // Ein ganzes Bild (ca. 300 kB) passt nur ins PSRAM.
  bild.setPsram(true);
  bild.setColorDepth(16);
  if (!bild.createSprite(320, 480)) {
    lcd.setTextColor(TFT_RED);
    lcd.drawString("PSRAM fehlt: in der IDE 'OPI PSRAM' waehlen", 4, 4);
    while (true) delay(1000);
  }

  buttonQueue = xQueueCreate(4, sizeof(uint8_t));

  WiFi.persistent(false);      // nichts ins Flash schreiben
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(WLAN_NAME, WLAN_PASSWORT);

  // Modbus-Server starten und die Register 0..R_ANZAHL-1 anlegen.
  mb.server();
  mb.addHreg(0, 0, R_ANZAHL);
  mb.onSetHreg(0, beiSchreiben, R_ANZAHL);

  xTaskCreatePinnedToCore(netzTask, "netz", 8192, nullptr, 1, nullptr, 0);
  zeichne();
}

// Laeuft staendig: Modbus bedienen, Touch abfragen, Zeitablaeufe, neu zeichnen.
// Hier kein langes delay() einbauen, sonst reagieren Touch und Modbus traege.
// Idee: Helligkeit nachts oder ohne Beruehrung mit lcd.setBrightness() senken.
void loop() {
  mb.task();
  touchPruefen();

  static uint32_t letztesZeichnen = 0;
  if (gedrueckt >= 0 && millis() - gedruecktUm > 800) { gedrueckt = -1; letztesZeichnen = 0; }
  if (menue && millis() - letzteBeruehrung > MENUE_ZURUECK_MS) { menue = false; letztesZeichnen = 0; }

  // hoechstens 2x pro Sekunde neu zeichnen
  if (millis() - letztesZeichnen > 500) {
    letztesZeichnen = millis();
    zeichne();
    static bool gemeldet = false;
    if (!gemeldet && WiFi.status() == WL_CONNECTED) {
      gemeldet = true;
      Serial.print("IP fuer Loxone: ");
      Serial.println(WiFi.localIP());
    }
  }
  delay(5);
}
