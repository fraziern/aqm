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

#include <Wire.h>
#include <U8g2lib.h>
#include <Preferences.h>
#include <Adafruit_NeoPixel.h>
#include <VOCGasIndexAlgorithm.h>
#include <NOxGasIndexAlgorithm.h>

// ---------- Settings ----------
const int PIN_SDA = 4;
const int PIN_SCL = 5;
const int PIN_BUTTON = 9;          // onboard BOOT button

const int PIN_LED = 6;
const int LED_COUNT = 8;             // LEDs on the stick
const bool LED_FLIP = false;         // true if the bar fills from the wrong end
const bool BOOT_DEMO = true;         // light show at power-up, about 2 s
const uint8_t LED_BRIGHTNESS = 80;   // 0 to 255

const int32_t LEVEL_ELEVATED = 150;  // 100 is the index's "typical air"
const int32_t LEVEL_HIGH = 250;

// VOC index at which each LED of the bar lights up
const int32_t BAR_STEPS[LED_COUNT] = {1, 80, 120, LEVEL_ELEVATED, 200, LEVEL_HIGH, 325, 400};

// The stock settings slowly accept a long print as "normal". These learn over
// 72 h and hold the baseline for up to 12 h while VOCs are raised.
const int32_t LEARN_HOURS = 72;
const int32_t HOLD_MINUTES = 720;

// ---------- Hardware ----------
U8G2_SH1106_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE, PIN_SCL, PIN_SDA);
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

uint32_t noticeUntil = 0;
const char *notice = "";

int barLit = 0;                    // how many LEDs of the bar are on

// ---------- SGP41 ----------
uint8_t crc8(const uint8_t *d) {
  uint8_t crc = 0xFF;
  for (int i = 0; i < 2; i++) {
    crc ^= d[i];
    for (int b = 0; b < 8; b++) crc = (crc & 0x80) ? (crc << 1) ^ 0x31 : crc << 1;
  }
  return crc;
}

void putWord(uint16_t w) {
  uint8_t d[2] = {(uint8_t)(w >> 8), (uint8_t)(w & 0xFF)};
  Wire.write(d, 2);
  Wire.write(crc8(d));
}

bool getWord(uint16_t &w) {
  uint8_t d[2];
  d[0] = Wire.read();
  d[1] = Wire.read();
  uint8_t crc = Wire.read();
  w = ((uint16_t)d[0] << 8) | d[1];
  return crc == crc8(d);
}

// 0x8000 and 0x6666 are the sensor's defaults: 50 % humidity and 25 C.
bool sgp41(uint16_t cmd, int words, uint16_t &voc, uint16_t &nox) {
  Wire.beginTransmission(SGP41_ADDR);
  Wire.write((uint8_t)(cmd >> 8));
  Wire.write((uint8_t)(cmd & 0xFF));
  putWord(0x8000);
  putWord(0x6666);
  if (Wire.endTransmission() != 0) return false;
  delay(55);
  if (Wire.requestFrom((int)SGP41_ADDR, words * 3) != words * 3) return false;
  if (!getWord(voc)) return false;
  if (words > 1 && !getWord(nox)) return false;
  return true;
}

// ---------- Screen ----------
const char *statusText() {
  if (vocIndex == 0) return "WARMING UP";
  if (vocIndex >= LEVEL_HIGH) return "HIGH: VENT";
  if (vocIndex >= LEVEL_ELEVATED) return "ELEVATED";
  return "BASELINE";       // deliberately not "good" or "safe"
}

void centered(const char *s, int y) {
  oled.drawStr((128 - oled.getStrWidth(s)) / 2, y, s);
}

void draw() {
  char buf[24];
  oled.clearBuffer();

  if (failures >= 3) {     // never leave an old reading on screen
    oled.setFont(u8g2_font_helvB10_tr);
    centered("SENSOR ERROR", 28);
    oled.setFont(u8g2_font_5x8_tr);
    centered("No reading. Check wiring", 46);
    oled.sendBuffer();
    return;
  }

  oled.setFont(u8g2_font_logisoso24_tn);
  if (vocIndex > 0) {
    snprintf(buf, sizeof(buf), "%ld", (long)vocIndex);
    oled.drawStr(0, 25, buf);
  }

  oled.setFont(u8g2_font_6x10_tr);
  oled.drawStr(60, 8, statusText());
  snprintf(buf, sizeof(buf), "NOx %ld", (long)noxIndex);
  oled.drawStr(60, 18, buf);
  if (cleanRaw > 0) {      // positive = more VOCs than the clean reference
    snprintf(buf, sizeof(buf), "Clean%+ld", (long)(cleanRaw - vocRawAvg));
    oled.drawStr(60, 28, buf);
  }

  if ((int32_t)(noticeUntil - millis()) > 0) {
    oled.drawFrame(0, 36, 128, 22);
    centered(notice, 50);
  } else {
    // Last two hours, with a dotted line at the ELEVATED level
    const int top = 33, bottom = 63;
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
void setBar(int count, uint32_t color) {
  static int shownCount = -1;
  static uint32_t shownColor = 0, sentAt = 0;
  if (count == shownCount && color == shownColor && millis() - sentAt < 1000) return;
  shownCount = count;
  shownColor = color;
  sentAt = millis();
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
// eight LEDs work. It isn't a reading, so the screen says so.
void bootDemo() {
  oled.clearBuffer();
  oled.setFont(u8g2_font_helvB10_tr);
  centered("LIGHT TEST", 36);
  oled.sendBuffer();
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

void updateLed() {
  if (failures >= 3) {                       // whole bar blinks red: no sensor
    setBar((millis() / 250) % 2 ? LED_COUNT : 0, RED);
  } else if (vocIndex == 0) {                // off: warming up
    setBar(0, GREEN);
  } else if (barColor(barLit) != GREEN) {
    setBar(barLit, barColor(barLit));
  } else {                                   // green only after 10 minutes
    setBar(seconds >= 600 ? barLit : 0, GREEN);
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
  Wire.begin(PIN_SDA, PIN_SCL);
  oled.begin();
  oled.setContrast(90);    // dimmer, to slow burn-in
  if (BOOT_DEMO) bootDemo();

  prefs.begin("airmon", false);
  cleanRaw = prefs.getFloat("clean", 0);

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
  checkButton();
  updateLed();
  if ((int32_t)(millis() - next) < 0) {
    delay(5);
    return;
  }
  next += 1000;            // the index needs exactly one reading a second

  uint16_t vocRaw = 0, noxRaw = 0;
  if (sgp41(CMD_MEASURE, 2, vocRaw, noxRaw)) {
    failures = 0;
    seconds++;
    vocIndex = vocAlgo.process(vocRaw);
    noxIndex = noxAlgo.process(noxRaw);
    updateLevel();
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
