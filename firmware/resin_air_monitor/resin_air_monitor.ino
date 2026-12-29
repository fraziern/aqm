// Resin printing air monitor
// ESP32-C3 SuperMini + SGP41 (VOC/NOx) + 1.3" SH1106 OLED, one shared I2C bus
//
// Shows whether VOCs are rising or falling compared with recent air. It does
// NOT measure ppm, identify resin fumes, or tell you that the air is safe.
//
// Wiring:  SDA -> GPIO4   SCL -> GPIO5   VCC -> 3V3   GND -> GND
// LED:     WS2812 8-LED stick. GPIO6 -> 330 ohm -> DIN    GND -> GND
//          Board 5V -> 1N4001 diode (stripe toward the LED) -> LED 5V
//          (GPIO8 and GPIO9 are avoided: they are boot strapping pins)
//
// Board:     "ESP32C3 Dev Module", USB CDC On Boot: Enabled
// Libraries: "U8g2" by oliver, "Sensirion Gas Index Algorithm" by Sensirion,
//            "Adafruit NeoPixel" by Adafruit

#include <U8g2lib.h>
#include <Preferences.h>
#include <Adafruit_NeoPixel.h>
#include <VOCGasIndexAlgorithm.h>
#include <NOxGasIndexAlgorithm.h>
#include <esp_system.h>

// ---------- Settings ----------
const int PIN_SDA = 4;
const int PIN_SCL = 5;
const int PIN_BUTTON = 9;          // onboard BOOT button

const int PIN_LED = 6;
const int LED_COUNT = 8;             // LEDs on the stick
const bool LED_FLIP = false;         // true if the bar fills from the wrong end
const bool BOOT_DEMO = true;         // light show at power-up, about 2 s
const uint8_t LED_BRIGHTNESS = 60;   // 0 to 255
const uint32_t BREATH_MS = 6000;     // length of one slow breath, 0 = steady light
const uint8_t BREATH_LOW = 20;       // dimmest point of a breath, 0 to LED_BRIGHTNESS

// Lowest screen row used, 0 to 63. The lid covers the rows from about 48 down.
// Raise it for a taller graph, or lower it if the bottom is still hidden.
const int SCREEN_BOTTOM = 46;

const int32_t LEVEL_ELEVATED = 150;  // 100 is the index's "typical air"
const int32_t LEVEL_HIGH = 250;

// NOx index, whose normal value is 1. 20 is Sensirion's example trigger level.
// The warning shows on the screen only: the LED bar follows VOCs.
const int32_t NOX_WARN = 20;         // starts above this
const int32_t NOX_CLEAR = 15;        // and ends below this

// VOC index at which each LED of the bar lights up
const int32_t BAR_STEPS[LED_COUNT] = {1, 80, 120, LEVEL_ELEVATED, 200, LEVEL_HIGH, 325, 400};

// The stock settings slowly accept a long print as "normal". These learn over
// 72 h and hold the baseline for up to 12 h while VOCs are raised.
const int32_t LEARN_HOURS = 72;
const int32_t HOLD_MINUTES = 720;

// ---------- Hardware ----------
uint8_t screenBytes(u8x8_t *u8x8, uint8_t msg, uint8_t n, void *data);
uint8_t screenDelay(u8x8_t *u8x8, uint8_t msg, uint8_t n, void *data);

// An SH1106 screen on this program's own I2C code, below
class Screen : public U8G2 {
 public:
  Screen() { u8g2_Setup_sh1106_i2c_128x64_noname_f(&u8g2, U8G2_R0, screenBytes, screenDelay); }
};
Screen oled;
VOCGasIndexAlgorithm vocAlgo;
NOxGasIndexAlgorithm noxAlgo;
Preferences prefs;
// If red and green come out swapped, change NEO_GRB to NEO_RGB
Adafruit_NeoPixel led(LED_COUNT, PIN_LED, NEO_GRB + NEO_KHZ800);

const uint8_t SGP41_ADDR = 0x59;
const uint16_t CMD_CONDITION = 0x2612;
const uint16_t CMD_MEASURE = 0x2619;

// ---------- State ----------
int32_t vocIndex = 0, noxIndex = 0;
float vocRawAvg = 0;               // smoothed raw signal, falls as VOCs rise
float cleanRaw = 0;                // stored clean-air reference, 0 = none
uint32_t seconds = 0;              // seconds of good readings
uint8_t failures = 0;

const int HISTORY = 120;           // one point per minute
uint16_t history[HISTORY];
int historyCount = 0;
int32_t minutePeak = 0;

uint32_t rulerUntil = 0;           // send r to show the ruler for 2 minutes
uint32_t noticeUntil = 0;
const char *notice = "";

int barLit = 0;                    // how many LEDs of the bar are on
bool noxHigh = false;

// ---------- Heartbeat ----------
// Runs on its own, so it still prints if the main program is stuck
const char *volatile step = "starting";
volatile uint32_t loopAt = 0;      // when the main loop last ran, 0 = not yet

void heartbeat(void *) {
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(2000));
    if (loopAt == 0 || millis() - loopAt > 3000)
      Serial.printf("# %lu s: busy with %s\n", (unsigned long)(millis() / 1000), step);
  }
}

// ---------- I2C bus ----------
// The ESP32's I2C hardware can hang for minutes if a signal is poor. This does
// the same job in plain code: slower, more forgiving, and it never waits long.
const int HALF_BIT = 5;            // microseconds. Raise it if long wires cause errors

uint8_t oledSeen = 0;              // the screen's address in the last test
bool sensorSeen = false;
uint32_t testedAt = 0;
const char *sdaState = "", *sclState = "";
uint32_t missed = 0;               // bytes that a device did not acknowledge

void busPins() {
  digitalWrite(PIN_SDA, HIGH);
  digitalWrite(PIN_SCL, HIGH);
  pinMode(PIN_SDA, OUTPUT_OPEN_DRAIN | PULLUP);
  pinMode(PIN_SCL, OUTPUT_OPEN_DRAIN | PULLUP);
  digitalWrite(PIN_SDA, HIGH);
  digitalWrite(PIN_SCL, HIGH);
}

void sdaSet(bool high) {
  digitalWrite(PIN_SDA, high);
  delayMicroseconds(HALF_BIT);
}

void sclLow() {
  digitalWrite(PIN_SCL, LOW);
  delayMicroseconds(HALF_BIT);
}

// Lets the clock rise, and waits up to 1 ms for a device that holds it down
bool sclHigh() {
  digitalWrite(PIN_SCL, HIGH);
  for (int i = 0; i < 200; i++) {
    delayMicroseconds(HALF_BIT);
    if (digitalRead(PIN_SCL) == HIGH) return true;
  }
  return false;
}

bool busWrite(uint8_t b) {
  for (int i = 7; i >= 0; i--) {
    sdaSet(b & (1 << i));
    sclHigh();
    sclLow();
  }
  sdaSet(true);
  bool acked = sclHigh() && digitalRead(PIN_SDA) == LOW;
  sclLow();
  return acked;
}

uint8_t busRead(bool more) {
  uint8_t b = 0;
  sdaSet(true);
  for (int i = 0; i < 8; i++) {
    sclHigh();
    b = (b << 1) | (digitalRead(PIN_SDA) == HIGH);
    sclLow();
  }
  sdaSet(!more);
  sclHigh();
  sclLow();
  sdaSet(true);
  return b;
}

// False if a line is held low, or if nothing answers at that address
bool busStart(uint8_t addr, bool read) {
  sdaSet(true);
  if (!sclHigh() || digitalRead(PIN_SDA) == LOW) return false;
  sdaSet(false);
  sclLow();
  return busWrite((addr << 1) | read);
}

void busStop() {
  sdaSet(false);
  sclHigh();
  sdaSet(true);
}

bool ping(uint8_t addr) {
  bool ok = busStart(addr, false);
  busStop();
  return ok;
}

const char *lineState(int pin) {
  pinMode(pin, INPUT_PULLUP);
  delay(2);
  if (digitalRead(pin) == LOW) return "HELD LOW: shorted to GND, or a board is wired wrong";
  pinMode(pin, INPUT_PULLDOWN);
  delay(2);
  if (digitalRead(pin) == LOW) return "FLOATING: wire not connected, or no power at the boards";
  return "ok";
}

void testBus() {
  step = "testing the SDA and SCL wires";
  sdaState = lineState(PIN_SDA);
  sclState = lineState(PIN_SCL);
  busPins();
  // Nine clocks free a device that stopped halfway through a reply
  for (int i = 0; i < 9; i++) {
    sclLow();
    sclHigh();
  }
  busStop();
  oledSeen = ping(0x3C) ? 0x3C : ping(0x3D) ? 0x3D : 0;
  sensorSeen = ping(0x59);
  testedAt = millis();
}

// Sends the display library's data
uint8_t screenBytes(u8x8_t *u8x8, uint8_t msg, uint8_t n, void *data) {
  uint8_t *d = (uint8_t *)data;
  switch (msg) {
    case U8X8_MSG_BYTE_START_TRANSFER:
      if (!busStart(u8x8_GetI2CAddress(u8x8) >> 1, false)) missed++;
      break;
    case U8X8_MSG_BYTE_SEND:
      while (n--)
        if (!busWrite(*d++)) missed++;
      break;
    case U8X8_MSG_BYTE_END_TRANSFER:
      busStop();
      break;
  }
  return 1;
}

uint8_t screenDelay(u8x8_t *u8x8, uint8_t msg, uint8_t n, void *data) {
  if (msg == U8X8_MSG_DELAY_MILLI) delay(n);
  return 1;
}

// ---------- SGP41 ----------
uint8_t crc8(const uint8_t *d) {
  uint8_t crc = 0xFF;
  for (int i = 0; i < 2; i++) {
    crc ^= d[i];
    for (int b = 0; b < 8; b++) crc = (crc & 0x80) ? (crc << 1) ^ 0x31 : crc << 1;
  }
  return crc;
}

bool putWord(uint16_t w) {
  uint8_t d[2] = {(uint8_t)(w >> 8), (uint8_t)(w & 0xFF)};
  bool ok = busWrite(d[0]);
  ok &= busWrite(d[1]);
  ok &= busWrite(crc8(d));
  return ok;
}

bool getWord(uint16_t &w, bool more) {
  uint8_t d[2];
  d[0] = busRead(true);
  d[1] = busRead(true);
  uint8_t crc = busRead(more);
  w = ((uint16_t)d[0] << 8) | d[1];
  return crc == crc8(d);
}

// 0x8000 and 0x6666 are the sensor's defaults: 50 % humidity and 25 C.
bool sgp41(uint16_t cmd, int words, uint16_t &voc, uint16_t &nox) {
  step = "reading the sensor";
  bool ok = busStart(SGP41_ADDR, false);
  ok = ok && busWrite(cmd >> 8) && busWrite(cmd & 0xFF) && putWord(0x8000) && putWord(0x6666);
  busStop();
  if (!ok) return false;
  delay(55);
  ok = busStart(SGP41_ADDR, true);
  if (ok) {
    ok = getWord(voc, words > 1);
    if (words > 1) ok &= getWord(nox, false);
  }
  busStop();
  return ok;
}

// ---------- Diagnostics ----------
// Lines that start with # in the serial output. Printed at startup, every 15 s
// while the screen or sensor is missing, and whenever you send the letter d.
uint8_t oledAddr = 0;              // 0 = no screen found

const char *resetText() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "power was connected";
    case ESP_RST_SW:       return "software restart, or a new upload";
    case ESP_RST_PANIC:    return "the program crashed";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return "the program got stuck (watchdog)";
    case ESP_RST_BROWNOUT: return "the supply voltage dipped (brownout)";
    default:               return "RESET button, USB or other";
  }
}

// Tests the wires again, and prints what it finds
void report() {
  testBus();
  Serial.printf("# ---- %lu s after startup. Last restart: %s (code %d)\n",
                (unsigned long)(millis() / 1000), resetText(), (int)esp_reset_reason());
  Serial.printf("# SDA (GPIO%d): %s\n", PIN_SDA, sdaState);
  Serial.printf("# SCL (GPIO%d): %s\n", PIN_SCL, sclState);
  Serial.printf("# Screen: %s\n", oledSeen ? "answers" : "NO ANSWER");
  Serial.printf("# Sensor: %s\n", sensorSeen ? "answers" : "NO ANSWER");
  for (uint8_t a = 0x08; a < 0x78; a++)
    if (a != oledSeen && a != SGP41_ADDR && ping(a))
      Serial.printf("# Something unexpected answers at 0x%02X\n", a);
  if (missed) Serial.printf("# The screen missed %lu bytes so far\n", (unsigned long)missed);
}

// ---------- Screen ----------
// Starts the screen whenever it appears, so that a loose wire recovers.
void checkScreen() {
  step = "checking the screen";
  static uint32_t missedBefore = 0;
  bool lost = missed != missedBefore;
  missedBefore = missed;
  if (oledAddr && !lost && ping(oledAddr)) return;
  if (oledAddr) Serial.println("# The screen dropped out");
  oledAddr = 0;
  oledSeen = ping(0x3C) ? 0x3C : ping(0x3D) ? 0x3D : 0;
  if (oledSeen == 0) return;
  step = "starting the screen";
  uint32_t t = millis();
  oled.setI2CAddress(oledSeen << 1);
  oled.begin();
  oled.setContrast(90);    // dimmer, to slow burn-in
  Serial.printf("# Screen started in %lu ms, %lu bytes missed\n",
                (unsigned long)(millis() - t), (unsigned long)(missed - missedBefore));
  missedBefore = missed;
  oledAddr = oledSeen;
}

const char *statusText() {
  if (vocIndex == 0) return "WARMING UP";
  if (vocIndex >= LEVEL_HIGH) return "HIGH: VENT";
  if (vocIndex >= LEVEL_ELEVATED) return "ELEVATED";
  return "BASELINE";       // deliberately not "good" or "safe"
}

void centered(const char *s, int y) {
  oled.drawStr((128 - oled.getStrWidth(s)) / 2, y, s);
}

// Shows which rows the lid hides. Ticks are 2 rows apart, numbered every 8.
// The outline is the very edge of the screen.
void drawRuler() {
  oled.setFont(u8g2_font_5x8_tr);
  oled.drawFrame(0, 0, 128, 64);
  for (int x = 8; x < 128; x += 64) {
    for (int y = 2; y < 63; y += 2) {
      oled.drawHLine(x, y, y % 8 == 0 ? 20 : 8);
      if (y % 8) continue;
      char buf[4];
      snprintf(buf, sizeof(buf), "%d", y);
      oled.drawStr(x + 24, y + 4, buf);
    }
  }
  oled.sendBuffer();
}

void draw() {
  if (oledAddr == 0) return;
  char buf[24];
  oled.clearBuffer();

  if ((int32_t)(rulerUntil - millis()) > 0) {
    drawRuler();
    return;
  }

  if (failures >= 3) {     // never leave an old reading on screen
    oled.setFont(u8g2_font_helvB10_tr);
    centered("SENSOR ERROR", 20);
    oled.setFont(u8g2_font_5x8_tr);
    centered("No reading. Check wiring", 38);
    oled.sendBuffer();
    return;
  }

  oled.setFont(u8g2_font_logisoso24_tn);
  if (vocIndex > 0) {
    snprintf(buf, sizeof(buf), "%ld", (long)vocIndex);
    oled.drawStr(0, 25, buf);
  }

  oled.setFont(u8g2_font_6x10_tr);
  // During a NOx warning, the status takes turns with it every 2 seconds
  bool showNox = noxHigh && (millis() / 2000) % 2;
  oled.drawStr(60, 8, showNox ? "NOx: VENT" : statusText());
  snprintf(buf, sizeof(buf), "NOx %ld", (long)noxIndex);
  if (noxHigh) {           // black on white
    oled.drawBox(58, 9, 70, 9);
    oled.setDrawColor(0);
  }
  oled.drawStr(60, 17, buf);
  oled.setDrawColor(1);
  if (cleanRaw > 0) {      // positive = more VOCs than the clean reference
    snprintf(buf, sizeof(buf), "Clean%+ld", (long)(cleanRaw - vocRawAvg));
    oled.drawStr(60, 26, buf);
  }

  const int top = 28, bottom = SCREEN_BOTTOM;
  if ((int32_t)(noticeUntil - millis()) > 0) {
    oled.drawFrame(0, top, 128, bottom - top + 1);
    centered(notice, (top + bottom) / 2 + 4);
  } else {
    // Last two hours, with a dotted line at the ELEVATED level
    int yLine = bottom - LEVEL_ELEVATED * (bottom - top) / 500;
    for (int x = 0; x < 128; x += 4) oled.drawPixel(x, yLine);
    for (int i = 0; i < historyCount; i++) {
      int h = (int)history[i] * (bottom - top) / 500;
      oled.drawVLine(4 + HISTORY - historyCount + i, bottom - h, h + 1);
    }
  }
  oled.sendBuffer();
}

void showNotice(const char *s) {
  notice = s;
  noticeUntil = millis() + 3000;
}

// ---------- LED ----------
const uint32_t RED = 0xFF0000, AMBER = 0xFF6000, GREEN = 0x00FF00;

// Sends on a change, and once a second in case the LEDs missed one.
void setBar(int count, uint32_t color, uint8_t brightness = LED_BRIGHTNESS) {
  static int shownCount = -1;
  static uint8_t shownBrightness = 0;
  static uint32_t shownColor = 0, sentAt = 0;
  if (count == shownCount && color == shownColor && brightness == shownBrightness &&
      millis() - sentAt < 1000) return;
  shownBrightness = brightness;
  shownCount = count;
  shownColor = color;
  sentAt = millis();
  led.setBrightness(brightness);
  led.clear();
  for (int i = 0; i < count; i++)
    led.setPixelColor(LED_FLIP ? LED_COUNT - 1 - i : i, color);
  led.show();
}

// Fills at once, but empties only 10 points below each step, so that the bar
// doesn't flicker when the reading sits right on one.
void updateLevel() {
  while (barLit < LED_COUNT && vocIndex >= BAR_STEPS[barLit]) barLit++;
  while (barLit > 1 && vocIndex < BAR_STEPS[barLit - 1] - 10) barLit--;
}

uint32_t barColor(int count) {
  if (count > 0 && BAR_STEPS[count - 1] >= LEVEL_HIGH) return RED;
  if (count > 0 && BAR_STEPS[count - 1] >= LEVEL_ELEVATED) return AMBER;
  return GREEN;
}

// Sweeps up through every level and back down. Also a quick check that all
// eight LEDs work. It isn't a reading. The screen starts after it.
void bootDemo() {
  for (int n = 1; n <= LED_COUNT; n++) {
    setBar(n, barColor(n));
    delay(130);
  }
  delay(400);
  for (int n = LED_COUNT - 1; n >= 0; n--) {
    setBar(n, barColor(n));
    delay(70);
  }
}

// Fades smoothly between LED_BRIGHTNESS and BREATH_LOW
uint8_t breath() {
  if (BREATH_MS == 0) return LED_BRIGHTNESS;
  float wave = (1 + cosf(2 * PI * (millis() % BREATH_MS) / BREATH_MS)) / 2;
  return BREATH_LOW + (LED_BRIGHTNESS - BREATH_LOW) * wave + 0.5f;
}

// The bar breathes while it shows a level. Fault blinks stay at full brightness.
void updateLed() {
  if (failures >= 3 && !oledSeen && !sensorSeen) {  // blinks amber: wiring fault
    setBar((millis() / 250) % 2 ? LED_COUNT : 0, AMBER);
  } else if (failures >= 3) {                // blinks red: no sensor
    setBar((millis() / 250) % 2 ? LED_COUNT : 0, RED);
  } else if (vocIndex == 0) {                // off: warming up
    setBar(0, GREEN);
  } else if (barColor(barLit) != GREEN) {
    setBar(barLit, barColor(barLit), breath());
  } else {                                   // green only after 10 minutes
    setBar(seconds >= 600 ? barLit : 0, GREEN, breath());
  }
}

// Runs on its own, so that reading the sensor and drawing the screen don't
// make the breathing stutter. After the light demo, only this uses the LEDs.
void ledTask(void *) {
  for (;;) {
    updateLed();
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

// ---------- Clean-air reference: hold BOOT for 2 s ----------
void checkButton() {
  static uint32_t downSince = 0;
  static bool done = false;
  if (digitalRead(PIN_BUTTON) == HIGH) {
    downSince = 0;
    done = false;
    return;
  }
  if (downSince == 0) downSince = millis();
  if (!done && millis() - downSince > 2000) {
    done = true;
    if (seconds < 600 || failures > 0) {
      showNotice("Wait 10 min first");
    } else {
      cleanRaw = vocRawAvg;
      prefs.putFloat("clean", cleanRaw);
      showNotice("Clean air saved");
    }
  }
}

void addHistory(int32_t v) {
  if (historyCount == HISTORY) {
    memmove(history, history + 1, (HISTORY - 1) * sizeof(history[0]));
    historyCount--;
  }
  history[historyCount++] = (uint16_t)v;
}

// ---------- Main ----------
void setup() {
  Serial.begin(115200);
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  led.begin();
  led.setBrightness(LED_BRIGHTNESS);
  setBar(0, GREEN);

  xTaskCreate(heartbeat, "heartbeat", 3072, nullptr, 2, nullptr);
  step = "the light demo";
  if (BOOT_DEMO) bootDemo();
  xTaskCreate(ledTask, "led", 3072, nullptr, 2, nullptr);

  report();
  checkScreen();

  step = "loading the saved reference";
  prefs.begin("airmon", false);
  if (prefs.isKey("clean")) cleanRaw = prefs.getFloat("clean", 0);

  vocAlgo.set_tuning_parameters(100, LEARN_HOURS, LEARN_HOURS, HOLD_MINUTES, 50, 230);

  // NOx pixel conditioning. Must not run for longer than 10 s.
  uint16_t raw, unused;
  for (int i = 0; i < 10; i++) {
    uint32_t t = millis();
    failures = sgp41(CMD_CONDITION, 1, raw, unused) ? 0 : failures + 1;
    draw();
    while (millis() - t < 1000) delay(5);
  }
  Serial.println("seconds,voc_index,nox_index,voc_raw,nox_raw");
}

void loop() {
  static uint32_t next = millis();
  loopAt = millis();
  checkButton();
  if ((int32_t)(millis() - next) < 0) {
    delay(5);
    return;
  }
  next += 1000;            // the index needs exactly one reading a second
  if ((int32_t)(millis() - next) > 5000) next = millis();  // don't race to catch up
  delay(1);

  checkScreen();
  bool asked = false;
  while (Serial.available()) {
    int c = Serial.read();
    if (c == 'd') asked = true;
    if (c == 'r') rulerUntil = millis() + 120000;
  }
  bool missing = oledAddr == 0 || failures >= 3;
  if (asked || (missing && millis() - testedAt > 15000)) report();

  uint16_t vocRaw = 0, noxRaw = 0;
  if (sgp41(CMD_MEASURE, 2, vocRaw, noxRaw)) {
    failures = 0;
    seconds++;
    vocIndex = vocAlgo.process(vocRaw);
    noxIndex = noxAlgo.process(noxRaw);
    updateLevel();
    if (noxIndex > NOX_WARN) noxHigh = true;
    else if (noxIndex < NOX_CLEAR) noxHigh = false;
    vocRawAvg = (vocRawAvg == 0) ? vocRaw : vocRawAvg + (vocRaw - vocRawAvg) / 30.0f;

    if (vocIndex > minutePeak) minutePeak = vocIndex;
    if (seconds % 60 == 0) {
      addHistory(minutePeak);
      minutePeak = 0;
    }
    Serial.printf("%lu,%ld,%ld,%u,%u\n", (unsigned long)seconds, (long)vocIndex,
                  (long)noxIndex, vocRaw, noxRaw);
  } else if (failures < 255) {
    failures++;
  }
  draw();
}
