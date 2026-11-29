/*
 * ============================================================================
 *  DIY LTC Timecode Generator – ESP32 (WEMOS/LOLIN32 Lite) + DS3231
 * ============================================================================
 *
 *  SMPTE-LTC (Linear Timecode), 24 oder 25 fps, Non-Drop-Frame.
 *  Der Timecode entspricht der Tageszeit der DS3231-RTC (Time-of-Day).
 *
 *  Genauigkeit:
 *    Das 1-Hz-Rechtecksignal (SQW) des DS3231 ist die Zeitreferenz. Jede
 *    Sekunde beginnt exakt auf der fallenden SQW-Flanke mit Frame 00. Innerhalb
 *    der Sekunde werden die Bits mit einem Hardware-Timer erzeugt, dessen Takt
 *    laufend gegen die SQW-Flanken nachgemessen wird. Dadurch driftet der
 *    Generator nur so viel wie der DS3231 (±2 ppm ≈ 0,17 s/Tag) und nicht wie
 *    der ESP32-Quarz.
 *
 *  Benötigt:
 *    - Arduino-ESP32 Core 3.x (ESP-IDF 5.x)
 *    - RTClib (Adafruit)
 *    Board-Auswahl in der Arduino IDE: "WEMOS LOLIN32 Lite"
 *
 * ----------------------------------------------------------------------------
 *  VERDRAHTUNG (alle Pins unten änderbar)
 * ----------------------------------------------------------------------------
 *
 *  DS3231-Modul        LOLIN32 Lite
 *    VCC  ............ GPIO 33  (RTC wird vom ESP mit Strom versorgt; im Deep
 *                               Sleep läuft sie über ihre Knopfzelle weiter)
 *    GND  ............ GND
 *    SDA  ............ GPIO 19
 *    SCL  ............ GPIO 23
 *    SQW  ............ GPIO 26  (1-Hz-Referenz; interner Pull-up aktiv)
 *
 *  Ein/Aus-Schalter (SPST oder SPDT)
 *    GPIO 32 ---o/ o--- GND        geschlossen = EIN, offen = AUS (Deep Sleep)
 *
 *  FPS-Schalter (SPST oder SPDT)
 *    GPIO 27 ---o/ o--- GND        geschlossen = 24 fps, offen = 25 fps
 *
 *  Status-LED: Onboard-LED an GPIO 22 (low-aktiv)
 *
 *  LTC-Ausgang GPIO 25 -> analoge Ausgangsstufe (Pegel + Flankensteilheit).
 *  Nur Standard-Bauteile: 330R, 220R, 10k, 100R, 100k, Keramik "104" (100 nF),
 *  2× Elko 10 µF.
 *
 *   GPIO25 --[R1 330R]--+--------------+--[R3 10k]--+------------- MIC-Abgriff
 *                       |              |            |
 *                   [R2 220R]   [C1 100nF "104"] [R4 100R]
 *                       |              |            |
 *                      GND            GND          GND
 *                       ^
 *                       +--- LINE-Abgriff = Knoten R1/R2/C1/R3 (~1,2-1,3 Vss)
 *
 *                     C2 = 2× Elko 10 µF, Minus an Minus in Reihe (bipolar, ~5 µF)
 *   LINE-Abgriff ----o\
 *                      o---(+ 10µF -)(- 10µF +)---+---- TRRS Tip + Ring1
 *   MIC-Abgriff  ----o                            |     (später parallel: BNC-Mitte)
 *                Umschalter LINE/MIC (SPDT)   [R5 100k] (definiert DC-Pegel)
 *                                                 |
 *   GND ------------------------------------------+---- TRRS Ring2 + Sleeve (BNC-Schirm)
 *
 *    - LINE NICHT direkt an GPIO 25 abgreifen (3,3 Vss, zu steile Flanken),
 *      sondern am Knoten zwischen R1 und R2, an dem auch C1 und R3 hängen.
 *    - LINE ≈ 1,2-1,3 Vss, Innenwiderstand ≈ 130 Ω: für TC-IN-Buchsen
 *      (BMPCC, Z CAM, RED, Tentacle-Eingänge …).
 *    - MIC ≈ 13 mVss: für Mikrofoneingänge (Timecode als Audiospur).
 *      Zu laut  -> R4 = 10R  (≈ 1,3 mVss).
 *      Zu leise -> R4 = 220R (≈ 28 mVss) oder R3 = 5k1 (≈ 25 mVss).
 *    - R1/R2 sind bewusst niederohmig: Nur so ergibt C1 = 100 nF die von
 *      SMPTE 12M geforderte Anstiegszeit (τ = 330R||220R · 100 nF ≈ 13 µs,
 *      10-90 % ≈ 29 µs, Soll 25 ±5 µs). GPIO 25 liefert dabei max. ~10 mA.
 *    - C2 blockt DC und schützt vor Plug-in-Power des Mikrofoneingangs.
 *      Zwei Elkos mit Minus an Minus vertragen Gleichspannung in beide Richtungen.
 *    - BNC-Erweiterung: BNC-Mitte an denselben Punkt wie TRRS Tip (nach C2),
 *      BNC-Schirm an GND. Für BNC am besten den LINE-Pegel verwenden.
 *    - Tip+Ring1 parallel: funktioniert mit TRS- (Stereo) und TRRS-Kabeln.
 *
 * ----------------------------------------------------------------------------
 *  BEDIENUNG
 * ----------------------------------------------------------------------------
 *  - Schalter EIN: ESP32 startet, liest die RTC, nach 1–2 s läuft der Timecode.
 *  - Schalter AUS: Ausgang stumm, WLAN aus, RTC-Versorgung aus, Deep Sleep.
 *  - FPS-Wechsel wird zur nächsten vollen Sekunde übernommen.
 *  - Zeit stellen: Nach dem Einschalten ist für WIFI_WINDOW_MS (Standard 5 min)
 *    ein WLAN-Access-Point aktiv (bleibt an, solange ein Gerät verbunden ist):
 *        SSID: LTC-Generator   Passwort: timecode
 *        Im Browser:  http://192.168.4.1
 *    "Handyzeit übernehmen" stellt die RTC auf die Zeit des Handys
 *    (Genauigkeit ~1 Frame, abhängig von der WLAN-Latenz).
 *
 *  Status-LED:
 *    kurzer Blitz pro Sekunde  = Timecode läuft
 *    langer Blitz pro Sekunde  = Timecode läuft, WLAN aktiv
 *    schnelles Blinken         = Fehler: kein SQW-Signal vom DS3231
 * ============================================================================
 */

#include <Arduino.h>
#include <Wire.h>
#include <RTClib.h>
#include <WiFi.h>
#include <WebServer.h>
#include "driver/gptimer.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_sleep.h"
#include "soc/soc.h"
#include "soc/gpio_reg.h"

// ---------------------------------------------------------------------------
//  Konfiguration
// ---------------------------------------------------------------------------
#define PIN_LTC_OUT       25   // LTC-Ausgang (muss < 32 sein)
#define PIN_FPS_SWITCH    27   // LOW = 24 fps, HIGH = 25 fps
#define PIN_POWER_SWITCH  32   // LOW = EIN, HIGH = AUS (muss RTC-GPIO sein)
#define PIN_RTC_SQW       26   // 1-Hz-SQW vom DS3231
#define PIN_RTC_POWER     33   // Versorgung des DS3231 (-1 = fest an 3V3)
#define PIN_I2C_SDA       19
#define PIN_I2C_SCL       23
#define PIN_LED           22   // Onboard-LED LOLIN32 Lite
#define LED_ACTIVE_LOW    true

#define WIFI_SSID         "LTC-Generator"
#define WIFI_PASSWORD     "timecode"          // mind. 8 Zeichen
#define WIFI_WINDOW_MS    (5UL * 60UL * 1000UL)

#define DEBUG_SERIAL      true

// Die Bits einer Sekunde werden etwas schneller getaktet als die gemessene
// Sekundenlänge, damit das letzte Halbbit garantiert vor der nächsten SQW-Flanke
// ausgegeben wird. Das letzte Halbbit wird dadurch um ~MARGIN µs länger
// (bei 250 µs Halbbitlänge unkritisch).
#define SCHEDULE_MARGIN_US  20

// ---------------------------------------------------------------------------
//  Globale Objekte
// ---------------------------------------------------------------------------
RTC_DS3231 rtc;
WebServer  server(80);
static gptimer_handle_t g_timer = nullptr;
static bool g_sqwIsrInstalled = false;

// ---------------------------------------------------------------------------
//  Zustand, der zwischen ISRs und loop() geteilt wird
//  (beide ISRs laufen auf Core 1 mit gleicher Priorität -> keine Verschachtelung)
// ---------------------------------------------------------------------------
static volatile bool     g_outputEnabled = true;
static volatile bool     g_running       = false;  // Bits der aktuellen Sekunde laufen
static volatile bool     g_tcValid       = false;  // Uhrzeit aus RTC übernommen
static volatile uint32_t g_tcSec         = 0;      // gesendete Sekunde des Tages (0..86399)
static volatile int32_t  g_tcOverride    = -1;     // wird bei nächster Flanke übernommen
static volatile uint8_t  g_fps           = 25;
static volatile uint8_t  g_pendingFps    = 25;

static volatile uint32_t g_halfIdx   = 0;          // Halbbit-Index in der Sekunde
static volatile uint32_t g_halfCount = 4000;       // fps * 80 Bits * 2
static volatile uint64_t g_nextAlarm = 0;
static volatile uint32_t g_step = 0, g_rem = 0, g_err = 0;
static volatile uint8_t  g_frame = 0;
static volatile bool     g_level = false;

static volatile uint64_t g_lastEdge   = 0;
static volatile bool     g_haveEdge   = false;
static volatile int32_t  g_periodQ8   = 1000000 << 8;  // gemessene µs/Sekunde * 256
static volatile bool     g_edgeFlag   = false;
static volatile uint32_t g_edgeCount  = 0;

static DRAM_ATTR uint8_t g_bits[80];               // aktuelles LTC-Frame

// ---------------------------------------------------------------------------
//  LTC-Frame kodieren (SMPTE 12M)
// ---------------------------------------------------------------------------
static inline void IRAM_ATTR putBits(uint8_t start, uint8_t value, uint8_t count) {
  for (uint8_t i = 0; i < count; i++) g_bits[start + i] = (value >> i) & 1;
}

static void IRAM_ATTR encodeFrame(uint32_t secOfDay, uint8_t frame, uint8_t fps) {
  const uint8_t hh = secOfDay / 3600;
  const uint8_t mm = (secOfDay / 60) % 60;
  const uint8_t ss = secOfDay % 60;

  for (uint8_t i = 0; i < 80; i++) g_bits[i] = 0;  // inkl. User-Bits & Flags = 0

  putBits( 0, frame % 10, 4);   // Frame Einer
  putBits( 8, frame / 10, 2);   // Frame Zehner   (Bit 10 Drop-Frame = 0, 11 Color = 0)
  putBits(16, ss % 10,    4);   // Sekunden Einer
  putBits(24, ss / 10,    3);   // Sekunden Zehner
  putBits(32, mm % 10,    4);   // Minuten Einer
  putBits(40, mm / 10,    3);   // Minuten Zehner
  putBits(48, hh % 10,    4);   // Stunden Einer
  putBits(56, hh / 10,    2);   // Stunden Zehner

  // Sync-Wort (Bits 64..79): 0011 1111 1111 1101
  g_bits[64] = 0; g_bits[65] = 0;
  for (uint8_t i = 66; i <= 77; i++) g_bits[i] = 1;
  g_bits[78] = 0; g_bits[79] = 1;

  // Polaritäts-Korrekturbit: Bit 59 bei 25 fps, Bit 27 bei 24/30 fps.
  // Sorgt für eine gerade Anzahl von 0-Bits (= gerade Anzahl 1-Bits) im Frame.
  uint8_t ones = 0;
  for (uint8_t i = 0; i < 80; i++) ones += g_bits[i];
  if (ones & 1) g_bits[(fps == 25) ? 59 : 27] = 1;
}

// ---------------------------------------------------------------------------
//  Ausgabe eines Halbbits (Biphase-Mark) + nächsten Timer-Alarm setzen
// ---------------------------------------------------------------------------
static inline void IRAM_ATTR writeLevel(bool high) {
  if (high) REG_WRITE(GPIO_OUT_W1TS_REG, 1UL << PIN_LTC_OUT);
  else      REG_WRITE(GPIO_OUT_W1TC_REG, 1UL << PIN_LTC_OUT);
}

static void IRAM_ATTR emitHalfBit() {
  const uint32_t hb       = g_halfIdx;
  const uint32_t inFrame  = hb % 160;
  const uint8_t  bit      = inFrame >> 1;
  const bool     secondHalf = inFrame & 1;

  if (inFrame == 0) {
    g_frame = hb / 160;
    encodeFrame(g_tcSec, g_frame, g_fps);
  }

  // Biphase-Mark: Pegelwechsel zu Beginn jedes Bits,
  // zusätzlicher Wechsel in der Bitmitte bei einer "1".
  if (!secondHalf || g_bits[bit]) {
    g_level = !g_level;
    writeLevel(g_level);
  }

  g_halfIdx = hb + 1;
  if (g_halfIdx < g_halfCount) {
    uint64_t next = g_nextAlarm + g_step;
    uint32_t err  = g_err + g_rem;
    if (err >= g_halfCount) { err -= g_halfCount; next++; }
    g_err = err;
    g_nextAlarm = next;

    gptimer_alarm_config_t alarm = {};
    alarm.alarm_count = next;
    alarm.flags.auto_reload_on_alarm = false;
    gptimer_set_alarm_action(g_timer, &alarm);
  } else {
    g_running = false;   // Sekunde fertig, warten auf nächste SQW-Flanke
  }
}

// Timer-Alarm: nächstes Halbbit
static bool IRAM_ATTR onTimerAlarm(gptimer_handle_t, const gptimer_alarm_event_data_t *e, void *) {
  // Veraltete Alarme (nach Neustart durch SQW-Flanke) ignorieren
  if (!g_running || e->count_value < g_nextAlarm) return false;
  emitHalfBit();
  return false;
}

// SQW-Flanke (fallend): neue Sekunde beginnt
static void IRAM_ATTR onSqwEdge(void *) {
  uint64_t now = 0;
  gptimer_get_raw_count(g_timer, &now);

  // Sekundenlänge in Timer-Ticks messen und filtern (Ausreißer > ±500 ppm verwerfen,
  // z.B. nach dem Stellen der Uhr)
  if (g_haveEdge) {
    uint32_t d = (uint32_t)(now - g_lastEdge);
    if (d > 999500 && d < 1000500) {
      const int32_t p = g_periodQ8;
      g_periodQ8 = p + ((((int32_t)d << 8) - p) >> 3);
    }
  }
  g_lastEdge = now;
  g_haveEdge = true;
  g_edgeCount = g_edgeCount + 1;
  g_edgeFlag = true;

  // Timecode-Sekunde weiterschalten
  if (g_tcOverride >= 0) {
    g_tcSec = (uint32_t)g_tcOverride;
    g_tcOverride = -1;
    g_tcValid = true;
  } else if (g_tcValid) {
    g_tcSec = (g_tcSec + 1) % 86400;
  }

  g_fps = g_pendingFps;

  if (!g_tcValid || !g_outputEnabled) {
    g_running = false;
    return;
  }

  // Zeitplan für die Halbbits dieser Sekunde berechnen
  const uint32_t n      = (uint32_t)g_fps * 160;
  const uint32_t period = (uint32_t)(g_periodQ8 >> 8) - SCHEDULE_MARGIN_US;
  g_halfCount = n;
  g_step      = period / n;
  g_rem       = period % n;
  g_err       = 0;
  g_halfIdx   = 0;
  g_nextAlarm = now;
  g_running   = true;

  emitHalfBit();   // Frame 00, erstes Halbbit sofort auf der Flanke
}

// ---------------------------------------------------------------------------
//  Hilfsfunktionen
// ---------------------------------------------------------------------------
static void setLed(bool on) {
  digitalWrite(PIN_LED, (on ^ LED_ACTIVE_LOW) ? HIGH : LOW);
}

static String tcString() {
  uint32_t s  = g_tcSec;
  uint8_t  fr = g_running ? (uint8_t)(g_halfIdx / 160) : 0;
  char buf[16];
  snprintf(buf, sizeof(buf), "%02u:%02u:%02u:%02u",
           (unsigned)(s / 3600), (unsigned)((s / 60) % 60), (unsigned)(s % 60), fr);
  return String(buf);
}

static uint32_t secOfDay(const DateTime &t) {
  return (uint32_t)t.hour() * 3600UL + (uint32_t)t.minute() * 60UL + t.second();
}

// ---------------------------------------------------------------------------
//  Deep Sleep (Ein/Aus-Schalter auf AUS)
// ---------------------------------------------------------------------------
static void goToSleep() {
  if (DEBUG_SERIAL) { Serial.println("Schalter AUS -> Deep Sleep"); Serial.flush(); }

  g_outputEnabled = false;
  if (g_running) delay(1100);        // laufende Sekunde sauber beenden
  writeLevel(false);
  setLed(false);

  server.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);

  if (g_sqwIsrInstalled) gpio_isr_handler_remove((gpio_num_t)PIN_RTC_SQW);
  if (PIN_RTC_POWER >= 0) {                  // DS3231 läuft auf Knopfzelle
    pinMode(PIN_RTC_POWER, OUTPUT);
    digitalWrite(PIN_RTC_POWER, LOW);
  }

  // Aufwecken, sobald der Schalter wieder auf EIN (LOW) steht
  rtc_gpio_init((gpio_num_t)PIN_POWER_SWITCH);
  rtc_gpio_set_direction((gpio_num_t)PIN_POWER_SWITCH, RTC_GPIO_MODE_INPUT_ONLY);
  rtc_gpio_pullup_en((gpio_num_t)PIN_POWER_SWITCH);
  rtc_gpio_pulldown_dis((gpio_num_t)PIN_POWER_SWITCH);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_POWER_SWITCH, 0);
  esp_deep_sleep_start();
}

// ---------------------------------------------------------------------------
//  Webinterface zum Stellen der Uhr
// ---------------------------------------------------------------------------
static const char INDEX_HTML[] PROGMEM = R"HTML(
<!doctype html><html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>LTC Generator</title>
<style>
 body{font-family:system-ui,sans-serif;background:#111;color:#eee;margin:0;padding:16px;text-align:center}
 #tc{font:700 2.6em ui-monospace,monospace;letter-spacing:.05em;margin:.4em 0}
 .info{color:#999;margin-bottom:1.5em}
 button,input{font-size:1.1em;padding:.6em 1em;border-radius:8px;border:0;margin:.3em}
 button{background:#e33;color:#fff;width:100%;max-width:320px}
 button.sec{background:#444}
 input{background:#222;color:#eee;width:9em}
 #msg{margin-top:1em;color:#8f8;min-height:1.2em}
</style></head><body>
<h2>LTC Timecode Generator</h2>
<div id="tc">--:--:--:--</div>
<div class="info" id="info"></div>
<button onclick="setPhone()">Handyzeit übernehmen</button><br><br>
<input type="time" id="man" step="1"><br>
<button class="sec" onclick="setManual()">Uhrzeit manuell setzen</button>
<div id="msg"></div>
<script>
function q(id){return document.getElementById(id)}
function send(d){
  const p=new URLSearchParams({y:d.getFullYear(),mo:d.getMonth()+1,d:d.getDate(),
    h:d.getHours(),mi:d.getMinutes(),s:d.getSeconds()});
  return fetch('/set?'+p).then(r=>r.text()).then(t=>q('msg').textContent=t)
    .catch(()=>q('msg').textContent='Fehler beim Senden');
}
function setPhone(){
  q('msg').textContent='Warte auf volle Sekunde …';
  // exakt auf der vollen Sekunde senden -> RTC-Sekundenzähler startet synchron
  setTimeout(()=>send(new Date(Math.round(Date.now()/1000)*1000)),1000-new Date().getMilliseconds());
}
function setManual(){
  const v=q('man').value; if(!v){q('msg').textContent='Bitte Uhrzeit eingeben';return}
  const [h,m,s]=v.split(':').map(Number); const d=new Date(); d.setHours(h,m,s||0,0); send(d);
}
function poll(){
  fetch('/status').then(r=>r.json()).then(j=>{
    q('tc').textContent=j.tc;
    q('info').textContent=j.fps+' fps · '+(j.running?'läuft':'wartet')+
      ' · Abweichung ESP-Quarz: '+j.ppm+' ppm · RTC '+j.temp+' °C';
  }).catch(()=>{});
}
setInterval(poll,250); poll();
</script></body></html>
)HTML";

static void handleRoot() {
  server.send_P(200, "text/html", INDEX_HTML);
}

static void handleStatus() {
  int32_t ppm = (g_periodQ8 >> 8) - 1000000;
  String json = "{\"tc\":\"" + tcString() + "\",\"fps\":" + String(g_fps) +
                ",\"running\":" + String(g_running ? "true" : "false") +
                ",\"ppm\":" + String(ppm) +
                ",\"temp\":" + String(rtc.getTemperature(), 1) + "}";
  server.send(200, "application/json", json);
}

static volatile bool g_needResync = true;

static void handleSet() {
  if (!server.hasArg("h") || !server.hasArg("mi") || !server.hasArg("s")) {
    server.send(400, "text/plain", "Parameter fehlen");
    return;
  }
  DateTime now = rtc.now();
  int y  = server.hasArg("y")  ? server.arg("y").toInt()  : now.year();
  int mo = server.hasArg("mo") ? server.arg("mo").toInt() : now.month();
  int d  = server.hasArg("d")  ? server.arg("d").toInt()  : now.day();
  int h  = server.arg("h").toInt();
  int mi = server.arg("mi").toInt();
  int s  = server.arg("s").toInt();
  if (h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 59) {
    server.send(400, "text/plain", "Ungültige Uhrzeit");
    return;
  }

  // Schreiben der Sekunden setzt den 1-Hz-Teiler des DS3231 zurück:
  // die nächste SQW-Flanke kommt genau 1 s nach diesem Zeitpunkt.
  DateTime t(y, mo, d, h, mi, s);
  rtc.adjust(t);
  g_tcOverride = (int32_t)((secOfDay(t) + 1) % 86400);
  g_needResync = true;

  char buf[48];
  snprintf(buf, sizeof(buf), "RTC gesetzt auf %02d:%02d:%02d", h, mi, s);
  server.send(200, "text/plain", buf);
  if (DEBUG_SERIAL) Serial.println(buf);
}

// ---------------------------------------------------------------------------
//  Setup
// ---------------------------------------------------------------------------
static bool          g_wifiOn = false;
static unsigned long g_bootMs = 0;

void setup() {
  if (DEBUG_SERIAL) Serial.begin(115200);

  pinMode(PIN_LED, OUTPUT);
  setLed(false);
  pinMode(PIN_LTC_OUT, OUTPUT);
  writeLevel(false);
  pinMode(PIN_FPS_SWITCH, INPUT_PULLUP);

  // Ein/Aus-Schalter: nach dem Aufwachen RTC-GPIO wieder freigeben
  rtc_gpio_deinit((gpio_num_t)PIN_POWER_SWITCH);
  pinMode(PIN_POWER_SWITCH, INPUT_PULLUP);
  delay(20);
  if (digitalRead(PIN_POWER_SWITCH) == HIGH) goToSleep();  // Schalter steht auf AUS

  // DS3231 versorgen und initialisieren
  if (PIN_RTC_POWER >= 0) {
    pinMode(PIN_RTC_POWER, OUTPUT);
    digitalWrite(PIN_RTC_POWER, HIGH);
    delay(50);
  }
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  if (!rtc.begin(&Wire)) {
    if (DEBUG_SERIAL) Serial.println("FEHLER: DS3231 nicht gefunden!");
  } else {
    if (rtc.lostPower()) {
      if (DEBUG_SERIAL) Serial.println("RTC hatte keinen Strom -> Kompilierzeit gesetzt");
      rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    }
    rtc.disable32K();
    rtc.writeSqwPinMode(DS3231_SquareWave1Hz);
  }

  g_pendingFps = (digitalRead(PIN_FPS_SWITCH) == LOW) ? 24 : 25;
  g_fps = g_pendingFps;

  // Hardware-Timer: freilaufend mit 1 MHz
  gptimer_config_t tcfg = {};
  tcfg.clk_src       = GPTIMER_CLK_SRC_DEFAULT;
  tcfg.direction     = GPTIMER_COUNT_UP;
  tcfg.resolution_hz = 1000000;
  ESP_ERROR_CHECK(gptimer_new_timer(&tcfg, &g_timer));
  gptimer_event_callbacks_t cbs = {};
  cbs.on_alarm = onTimerAlarm;
  ESP_ERROR_CHECK(gptimer_register_event_callbacks(g_timer, &cbs, nullptr));
  ESP_ERROR_CHECK(gptimer_enable(g_timer));
  ESP_ERROR_CHECK(gptimer_start(g_timer));

  // SQW-Interrupt (bewusst ohne ESP_INTR_FLAG_IRAM, damit er bei Flash-Zugriffen
  // z.B. durch WLAN sicher verzögert statt abzustürzen)
  gpio_config_t io = {};
  io.pin_bit_mask = 1ULL << PIN_RTC_SQW;
  io.mode         = GPIO_MODE_INPUT;
  io.pull_up_en   = GPIO_PULLUP_ENABLE;
  io.pull_down_en = GPIO_PULLDOWN_DISABLE;
  io.intr_type    = GPIO_INTR_NEGEDGE;
  gpio_config(&io);
  gpio_install_isr_service(0);  // ESP_ERR_INVALID_STATE, falls schon installiert -> ok
  gpio_isr_handler_add((gpio_num_t)PIN_RTC_SQW, onSqwEdge, nullptr);
  g_sqwIsrInstalled = true;

  // WLAN-Access-Point zum Stellen der Uhr
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_SSID, WIFI_PASSWORD);
  server.on("/", handleRoot);
  server.on("/status", handleStatus);
  server.on("/set", handleSet);
  server.begin();
  g_wifiOn = true;
  g_bootMs = millis();

  if (DEBUG_SERIAL) {
    Serial.printf("LTC Generator gestartet, %u fps. WLAN '%s' -> http://%s\n",
                  g_fps, WIFI_SSID, WiFi.softAPIP().toString().c_str());
  }
}

// ---------------------------------------------------------------------------
//  Loop
// ---------------------------------------------------------------------------
void loop() {
  static unsigned long lastEdgeMs   = 0;
  static unsigned long checkAtMs    = 0;
  static bool          checkPending = false;
  static uint32_t      edgesSinceCheck = 0;
  static int           powerStable  = 0;
  static int           fpsLast      = -1;
  static unsigned long fpsChangedMs = 0;
  const unsigned long  nowMs = millis();

  // --- Ein/Aus-Schalter (entprellt) ---
  if (digitalRead(PIN_POWER_SWITCH) == HIGH) {
    if (++powerStable > 50) goToSleep();   // ~50 ms stabil AUS
  } else {
    powerStable = 0;
  }

  // --- FPS-Schalter (entprellt, Übernahme zur nächsten vollen Sekunde) ---
  int fpsNow = (digitalRead(PIN_FPS_SWITCH) == LOW) ? 24 : 25;
  if (fpsNow != fpsLast) { fpsLast = fpsNow; fpsChangedMs = nowMs; }
  if (nowMs - fpsChangedMs > 50 && fpsNow != g_pendingFps) {
    g_pendingFps = fpsNow;
    if (DEBUG_SERIAL) Serial.printf("Framerate -> %d fps\n", fpsNow);
  }

  // --- Nach jeder SQW-Flanke: Status, ggf. Abgleich mit der RTC ---
  if (g_edgeFlag) {
    g_edgeFlag = false;
    lastEdgeMs = nowMs;
    edgesSinceCheck++;
    // RTC 100 ms nach der Flanke lesen (Sekundenregister ist dann sicher aktualisiert)
    if (!g_tcValid || g_needResync || edgesSinceCheck >= 10) {
      checkPending = true;
      checkAtMs = nowMs + 100;
    }
    if (DEBUG_SERIAL && g_running) {
      Serial.printf("TC %s  %u fps  ESP-Quarz %+d ppm\n",
                    tcString().c_str(), g_fps, (int)((g_periodQ8 >> 8) - 1000000));
    }
    // LED-Blitz zum Sekundenbeginn
    if (g_running) setLed(true);
  }
  if (g_running && nowMs - lastEdgeMs > (g_wifiOn ? 200UL : 20UL)) setLed(false);

  if (checkPending && (long)(nowMs - checkAtMs) >= 0) {
    checkPending = false;
    edgesSinceCheck = 0;
    uint32_t rtcSec = secOfDay(rtc.now());
    if (!g_tcValid || rtcSec != g_tcSec) {
      // Ab der nächsten Flanke mit der korrekten Zeit weitermachen
      g_tcOverride = (int32_t)((rtcSec + 1) % 86400);
      if (DEBUG_SERIAL && g_tcValid) Serial.println("TC an RTC neu ausgerichtet");
    }
    g_needResync = false;
  }

  // --- Fehler: kein SQW-Signal ---
  if (nowMs - lastEdgeMs > 2500) {
    setLed((nowMs / 100) & 1);
    static unsigned long lastWarn = 0;
    if (DEBUG_SERIAL && nowMs - lastWarn > 2000) {
      lastWarn = nowMs;
      Serial.println("FEHLER: kein 1-Hz-Signal vom DS3231 (SQW-Verbindung prüfen)");
    }
  }

  // --- WLAN ---
  if (g_wifiOn) {
    server.handleClient();
    if (nowMs - g_bootMs > WIFI_WINDOW_MS && WiFi.softAPgetStationNum() == 0) {
      server.stop();
      WiFi.softAPdisconnect(true);
      WiFi.mode(WIFI_OFF);
      g_wifiOn = false;
      if (DEBUG_SERIAL) Serial.println("WLAN abgeschaltet (Akku sparen)");
    }
  }

  delay(1);
}
