// ============================================================
//  HARSHANA ROBO LABS - Signal Generator (Menu version) v1.0
//  Arduino Uno/Nano + SSD1306 OLED + 5 push buttons + active buzzer
//  Output: D9 (PWM) -> 2-stage RC filter -> amp
//  Libraries: Adafruit SSD1306, Adafruit GFX (EEPROM is built in)
//
//  Buttons:
//    Menu / lists : UP/DOWN = move, STEP = OK, WAVE = back
//    Generator    : WAVE = change wave (hold = menu), UP/DOWN = freq,
//                   STEP = step size, DUTY(MODE) = UP/DOWN edits FREQ/AMP/DUTY
//    Sweep        : WAVE = change wave (hold = menu), UP/DOWN = sweep time,
//                   STEP = pause/play
// ============================================================
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <EEPROM.h>

Adafruit_SSD1306 oled(128, 64, &Wire, -1);

// ---------------- Pins ----------------
const uint8_t BTN_WAVE = 5;
const uint8_t BTN_UP = 4;
const uint8_t BTN_DOWN = 12;
const uint8_t BTN_STEP = 11;
const uint8_t BTN_DUTY = 10;  // MODE: choose what UP/DOWN changes
const uint8_t BUZZER = 13;    // ACTIVE buzzer

// ---------------- Signal engine ----------------
enum Wave : uint8_t { SINE,
                      TRIANGLE,
                      SAW,
                      SQUARE };
const char* waveNames[] = { "SINE", "TRIANGLE", "SAWTOOTH", "SQUARE" };

uint8_t sineTable[256];
volatile uint8_t waveType = SINE;
volatile uint32_t phaseAcc = 0;
volatile uint32_t phaseInc = 0;
volatile bool outOn = false;     // output muted when false
volatile uint8_t dutyThr = 128;  // square duty threshold (duty*256/100)

const uint32_t SAMPLE_RATE = 31250;
const uint16_t FREQ_MIN = 1;
const uint16_t FREQ_MAX = 5000;

uint16_t freq = 1000;
const uint16_t steps[] = { 1, 10, 100, 1000 };
uint8_t stepIdx = 2;
uint8_t amp = 100;               // 10..100 %
volatile uint16_t ampMul = 256;  // amp * 256 / 100
uint8_t duty = 50;               // 5..95 %

inline uint8_t sampleWave(uint8_t type, uint8_t idx) {
  switch (type) {
    case SINE: return sineTable[idx];
    case TRIANGLE: return idx < 128 ? idx * 2 : (255 - idx) * 2;
    case SAW: return idx;
    default: return idx < dutyThr ? 255 : 0;  // SQUARE
  }
}

ISR(TIMER2_COMPA_vect) {
  if (!outOn) {
    OCR1A = 0;
    return;
  }
  phaseAcc += phaseInc;
  uint8_t s = sampleWave(waveType, phaseAcc >> 24);
  // scale around the centre (128) by the amplitude
  OCR1A = 128 + ((((int16_t)s - 128) * (int16_t)ampMul) >> 8);
}

void applyFrequency(uint16_t f) {
  uint32_t inc = (uint32_t)(((double)f * 4294967296.0) / SAMPLE_RATE);
  noInterrupts();
  phaseInc = inc;
  interrupts();
}

void applyDuty() {
  uint8_t thr = (uint16_t)duty * 256 / 100;
  noInterrupts();
  dutyThr = thr;
  interrupts();
}

void applyAmp() {
  uint16_t m = (uint16_t)amp * 256 / 100;
  noInterrupts();
  ampMul = m;
  interrupts();
}

// ---------------- Saved settings (EEPROM) ----------------
struct Settings {
  uint8_t magic;
  uint8_t buzzer;  // 0/1
  uint8_t bright;  // 0..3
  uint8_t splash;  // 0/1
  uint16_t freq;
  uint8_t wave;
  uint8_t stepIdx;
  uint8_t duty;
  uint8_t amp;
  uint16_t vcc;  // supply voltage in mV (used for the Vpp display)
};
Settings cfg;
const uint8_t MAGIC = 0xA8;

void defaultCfg() {
  cfg.magic = MAGIC;
  cfg.buzzer = 1;
  cfg.bright = 3;
  cfg.splash = 1;
  cfg.freq = 1000;
  cfg.wave = SINE;
  cfg.stepIdx = 2;
  cfg.duty = 50;
  cfg.amp = 100;
  cfg.vcc = 5000;
}

void saveCfg() {
  cfg.freq = freq;
  cfg.wave = waveType;
  cfg.stepIdx = stepIdx;
  cfg.duty = duty;
  cfg.amp = amp;
  EEPROM.put(0, cfg);  // only changed bytes are written
}

void loadCfg() {
  EEPROM.get(0, cfg);
  if (cfg.magic != MAGIC) {
    defaultCfg();
    EEPROM.put(0, cfg);
  }
  if (cfg.freq < FREQ_MIN || cfg.freq > FREQ_MAX) cfg.freq = 1000;
  if (cfg.wave > 3) cfg.wave = SINE;
  if (cfg.stepIdx > 3) cfg.stepIdx = 2;
  if (cfg.duty < 5 || cfg.duty > 95) cfg.duty = 50;
  if (cfg.bright > 3) cfg.bright = 3;
  if (cfg.buzzer > 1) cfg.buzzer = 1;
  if (cfg.splash > 1) cfg.splash = 1;
  freq = cfg.freq;
  waveType = cfg.wave;
  stepIdx = cfg.stepIdx;
  if (cfg.amp < 10 || cfg.amp > 100) cfg.amp = 100;
  if (cfg.vcc < 4500 || cfg.vcc > 5300) cfg.vcc = 5000;
  duty = cfg.duty;
  amp = cfg.amp;
  applyDuty();
  applyAmp();
}

void applyBrightness() {
  static const uint8_t lv[4] = { 5, 60, 130, 255 };
  oled.ssd1306_command(SSD1306_SETCONTRAST);
  oled.ssd1306_command(lv[cfg.bright]);
}

// ---------------- Buzzer (non-blocking) ----------------
unsigned long buzzOff = 0;

void beep(unsigned int ms) {
  if (!cfg.buzzer) return;
  digitalWrite(BUZZER, HIGH);
  buzzOff = millis() + ms;
}

// ---------------- Buttons ----------------
enum { B_WAVE,
       B_UP,
       B_DOWN,
       B_STEP,
       B_DUTY };
const uint8_t NB = 5;
const uint8_t btnPins[NB] = { BTN_WAVE, BTN_UP, BTN_DOWN, BTN_STEP, BTN_DUTY };

bool bDown[NB];
bool longFired[NB];
unsigned long bChg[NB], bStart[NB], bRep[NB];
bool evClick[NB];  // released after a short press
bool evLong[NB];   // held for 700 ms (fires once)
bool evRep[NB];    // press + auto repeat while held

void scanButtons() {
  unsigned long now = millis();
  for (uint8_t i = 0; i < NB; i++) {
    evClick[i] = evLong[i] = evRep[i] = false;
    bool d = (digitalRead(btnPins[i]) == LOW);
    if (d && !bDown[i] && now - bChg[i] > 25) {  // pressed
      bDown[i] = true;
      bChg[i] = now;
      bStart[i] = now;
      bRep[i] = now + 400;
      longFired[i] = false;
      evRep[i] = true;
    } else if (!d && bDown[i] && now - bChg[i] > 25) {  // released
      bDown[i] = false;
      bChg[i] = now;
      if (!longFired[i]) evClick[i] = true;
    } else if (d && bDown[i]) {  // held
      if (!longFired[i] && now - bStart[i] >= 700) {
        longFired[i] = true;
        evLong[i] = true;
      }
      if (now >= bRep[i]) {
        evRep[i] = true;
        bRep[i] = now + 120;
      }
    }
  }
}

// ---------------- Screens / state ----------------
enum Screen : uint8_t { SCR_MENU,
                        SCR_GEN,
                        SCR_SWEEP,
                        SCR_PRESET,
                        SCR_SET,
                        SCR_ABOUT };
uint8_t screen = SCR_MENU;
bool needDraw = true;
uint8_t menuSel = 0, setSel = 0, presetSel = 0, listTop = 0;
uint8_t editMode = 0;  // generator: 0 = FREQ, 1 = AMP, 2 = DUTY (square only)

const uint8_t MENU_N = 5;
const uint8_t SET_N = 5;
const uint16_t presets[] = { 50, 100, 440, 1000, 2000, 5000 };
const uint8_t PRESET_N = 6;

// auto save
bool dirty = false;
unsigned long lastChange = 0;
void changed() {
  needDraw = true;
  dirty = true;
  lastChange = millis();
}

// sweep
const uint8_t sweepSecs[4] = { 5, 10, 20, 30 };
uint8_t sweepTimeIdx = 1;
const uint16_t sweepStart = 20, sweepEnd = 5000;
float sweepFrac = 0;
bool sweepRun = true;
unsigned long sweepLast = 0;
uint16_t sweepFreq = 20;

void enterScreen(uint8_t s) {
  screen = s;
  listTop = 0;
  needDraw = true;
  outOn = (s == SCR_GEN || s == SCR_SWEEP);
  if (s == SCR_GEN) {
    editMode = 0;
    applyFrequency(freq);
  }
  if (s == SCR_SWEEP) {
    sweepFrac = 0;
    sweepRun = true;
    sweepLast = millis();
    sweepFreq = sweepStart;
    applyFrequency(sweepFreq);
  }
  if (s == SCR_PRESET) presetSel = 0;
  if (s == SCR_SET) setSel = 0;
}

// ---------------- Drawing helpers ----------------
void splashScreen() {
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.drawRoundRect(0, 0, 128, 64, 6, SSD1306_WHITE);
  oled.setTextSize(2);
  oled.setCursor(16, 6);
  oled.print(F("HARSHANA"));//if you can change this code lines for change startup name
  oled.setCursor(10, 24);
  oled.print(F("ROBO LABS"));
  oled.drawFastHLine(10, 43, 108, SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(22, 47);
  oled.print(F("Signal Generator"));
  oled.drawRect(14, 57, 100, 4, SSD1306_WHITE);
  for (uint8_t p = 0; p <= 96; p += 4) {  // loading bar
    oled.fillRect(16, 58, p, 2, SSD1306_WHITE);
    oled.display();
    delay(60);
  }
}

// generic list: title bar + 4 visible rows + scrollbar
void drawList(const __FlashStringHelper* title, uint8_t n, uint8_t sel, void (*item)(uint8_t)) {
  if (sel < listTop) listTop = sel;
  if (sel > listTop + 3) listTop = sel - 3;

  oled.clearDisplay();
  oled.fillRect(0, 0, 128, 11, SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_BLACK);
  oled.setCursor(4, 2);
  oled.print(title);

  for (uint8_t r = 0; r < 4; r++) {
    uint8_t i = listTop + r;
    if (i >= n) break;
    int y = 14 + r * 12;
    if (i == sel) {
      oled.fillRect(0, y - 2, 124, 12, SSD1306_WHITE);
      oled.setTextColor(SSD1306_BLACK);
    } else {
      oled.setTextColor(SSD1306_WHITE);
    }
    oled.setCursor(6, y);
    item(i);
  }

  if (n > 4) {  // scrollbar
    int th = 200 / n;
    int ty = 13 + (50 - th) * listTop / (n - 4);
    oled.fillRect(126, ty, 2, th, SSD1306_WHITE);
  }
  oled.display();
}

void menuItem(uint8_t i) {
  switch (i) {
    case 0: oled.print(F("Signal Generator")); break;
    case 1: oled.print(F("Sweep Mode")); break;
    case 2: oled.print(F("Presets")); break;
    case 3: oled.print(F("Settings")); break;
    default: oled.print(F("About")); break;
  }
}

void setItem(uint8_t i) {
  int y = oled.getCursorY();
  switch (i) {
    case 0:
      oled.print(F("Buzzer"));
      oled.setCursor(96, y);
      oled.print(cfg.buzzer ? F("ON") : F("OFF"));
      break;
    case 1:
      oled.print(F("Brightness"));
      oled.setCursor(96, y);
      switch (cfg.bright) {
        case 0: oled.print(F("LOW")); break;
        case 1: oled.print(F("MED")); break;
        case 2: oled.print(F("HIGH")); break;
        default: oled.print(F("MAX")); break;
      }
      break;
    case 2:
      oled.print(F("Startup Logo"));
      oled.setCursor(96, y);
      oled.print(cfg.splash ? F("ON") : F("OFF"));
      break;
    case 3:
      {
        oled.print(F("Vcc Cal"));
        oled.setCursor(90, y);
        oled.print(cfg.vcc / 1000);
        oled.print('.');
        uint8_t c = (cfg.vcc % 1000) / 10;
        if (c < 10) oled.print('0');
        oled.print(c);
        oled.print('V');
        break;
      }
    default:
      oled.print(F("Reset Settings"));
      break;
  }
}

void presetItem(uint8_t i) {
  oled.print(presets[i]);
  oled.print(F(" Hz"));
  if (presets[i] == 440) oled.print(F("  (A4)"));
}

// Peak-to-peak voltage at the RC filter output (before the pot / op-amp).
// 8-bit PWM: Vpp = Vcc * 255 * amp% / 256
void printVpp() {
  uint32_t mv = (uint32_t)cfg.vcc * 255UL * amp / 25600UL;
  oled.print(mv / 1000);
  oled.print('.');
  uint8_t c = (mv % 1000) / 10;
  if (c < 10) oled.print('0');
  oled.print(c);
  oled.print(F(" Vpp"));
}

void drawGenerator() {
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);

  oled.setTextSize(1);
  oled.setCursor(0, 2);
  oled.print(waveNames[waveType]);
  oled.setCursor(72, 2);
  oled.print(F("STEP:"));
  oled.print(steps[stepIdx]);

  oled.setTextSize(2);
  oled.setCursor(0, 16);
  oled.print(freq);
  oled.setTextSize(1);
  oled.print(F(" Hz"));

  // marker for the parameter that UP/DOWN currently edits
  if (editMode == 0) oled.drawFastHLine(0, 33, 76, SSD1306_WHITE);

  uint8_t ampY = (waveType == SQUARE) ? 26 : 20;
  if (waveType == SQUARE) {
    if (editMode == 2) {
      oled.fillRect(78, 14, 50, 10, SSD1306_WHITE);
      oled.setTextColor(SSD1306_BLACK);
    }
    oled.setCursor(80, 16);
    oled.print(F("DUTY "));
    oled.print(duty);
    oled.print(F("%"));
    oled.setTextColor(SSD1306_WHITE);
  }
  if (editMode == 1) {
    oled.fillRect(78, ampY - 2, 50, 10, SSD1306_WHITE);
    oled.setTextColor(SSD1306_BLACK);
  }
  oled.setCursor(80, ampY);
  printVpp();
  oled.setTextColor(SSD1306_WHITE);

  oled.drawFastHLine(0, 62, 128, SSD1306_WHITE);
  int prevY = 0;
  for (int x = 0; x < 128; x++) {
    uint8_t idx = (x * 4) & 0xFF;
    int sv = 128 + (((int)sampleWave(waveType, idx) - 128) * amp / 100);
    int y = 61 - (sv * 26 / 255);
    if (x > 0) oled.drawLine(x - 1, prevY, x, y, SSD1306_WHITE);
    prevY = y;
  }
  oled.display();
}

void drawSweep() {
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);

  oled.setTextSize(1);
  oled.setCursor(0, 2);
  oled.print(waveNames[waveType]);
  oled.print(F(" SWEEP"));
  oled.setCursor(96, 2);
  oled.print(F("T:"));
  oled.print(sweepSecs[sweepTimeIdx]);
  oled.print(F("s"));

  oled.setTextSize(2);
  oled.setCursor(0, 16);
  oled.print(sweepFreq);
  oled.setTextSize(1);
  oled.print(F(" Hz"));
  oled.setCursor(80, 20);
  printVpp();

  oled.drawRect(0, 40, 128, 8, SSD1306_WHITE);
  oled.fillRect(2, 42, (int)(sweepFrac * 124), 4, SSD1306_WHITE);

  oled.setCursor(0, 53);
  oled.print(F("UP/DN:time STEP:"));
  oled.print(sweepRun ? F("pause") : F("play"));
  oled.display();
}

void drawAbout() {
  oled.clearDisplay();
  oled.fillRect(0, 0, 128, 11, SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_BLACK);
  oled.setCursor(4, 2);
  oled.print(F("ABOUT"));
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(0, 14);
  oled.print(F("HARSHANA ROBO LABS")); // if you can change this code line for change about 
  oled.setCursor(0, 26);
  oled.print(F("Signal Generator v1.0"));
  oled.setCursor(0, 38);
  oled.print(F("Range 1Hz - 5kHz"));
  oled.setCursor(0, 50);
  oled.print(F("Hold WAVE: menu"));
  oled.display();
}

void drawScreen() {
  switch (screen) {
    case SCR_MENU: drawList(F("MAIN MENU"), MENU_N, menuSel, menuItem); break;
    case SCR_GEN: drawGenerator(); break;
    case SCR_SWEEP: drawSweep(); break;
    case SCR_PRESET: drawList(F("PRESETS"), PRESET_N, presetSel, presetItem); break;
    case SCR_SET: drawList(F("SETTINGS"), SET_N, setSel, setItem); break;
    default: drawAbout(); break;
  }
}

// ---------------- Screen logic ----------------
void handleMenu() {
  if (evRep[B_UP]) {
    menuSel = (menuSel == 0) ? MENU_N - 1 : menuSel - 1;
    beep(15);
    needDraw = true;
  }
  if (evRep[B_DOWN]) {
    menuSel = (menuSel + 1) % MENU_N;
    beep(15);
    needDraw = true;
  }
  if (evClick[B_STEP]) {
    beep(60);
    switch (menuSel) {
      case 0: enterScreen(SCR_GEN); break;
      case 1: enterScreen(SCR_SWEEP); break;
      case 2: enterScreen(SCR_PRESET); break;
      case 3: enterScreen(SCR_SET); break;
      default: enterScreen(SCR_ABOUT); break;
    }
  }
}

void handleGenerator() {
  if (evLong[B_WAVE]) {
    if (dirty) {
      saveCfg();
      dirty = false;
    }
    beep(40);
    enterScreen(SCR_MENU);
    return;
  }
  if (evClick[B_WAVE]) {
    waveType = (waveType + 1) % 4;
    if (waveType != SQUARE && editMode == 2) editMode = 0;
    beep(60);
    changed();
  }
  if (evClick[B_STEP]) {
    stepIdx = (stepIdx + 1) % 4;
    beep(60);
    changed();
  }
  // MODE button: FREQ -> AMP -> DUTY (square only) -> FREQ ...
  if (evClick[B_DUTY]) {
    editMode = (editMode + 1) % 3;
    if (editMode == 2 && waveType != SQUARE) editMode = 0;
    beep(40);
    needDraw = true;
  }

  // UP / DOWN change whichever parameter is selected
  int8_t dir = 0;
  if (evRep[B_UP]) dir = 1;
  if (evRep[B_DOWN]) dir = -1;
  if (dir) {
    if (editMode == 0) {
      long nf = (long)freq + dir * (long)steps[stepIdx];
      freq = constrain(nf, (long)FREQ_MIN, (long)FREQ_MAX);
      applyFrequency(freq);
    } else if (editMode == 1) {
      int na = (int)amp + dir * 5;  // 5 % steps, 10..100 %
      amp = constrain(na, 10, 100);
      applyAmp();
    } else {
      int nd = (int)duty + dir * 5;  // 5 % steps, 5..95 %
      duty = constrain(nd, 5, 95);
      applyDuty();
    }
    beep(15);
    changed();
  }
}

void handleSweep() {
  if (evLong[B_WAVE]) {
    beep(40);
    enterScreen(SCR_MENU);
    return;
  }
  if (evClick[B_WAVE]) {
    waveType = (waveType + 1) % 4;
    beep(60);
    needDraw = true;
  }
  if (evClick[B_STEP]) {
    sweepRun = !sweepRun;
    beep(60);
    needDraw = true;
  }
  if (evRep[B_UP] && sweepTimeIdx < 3) {
    sweepTimeIdx++;
    beep(15);
    needDraw = true;
  }
  if (evRep[B_DOWN] && sweepTimeIdx > 0) {
    sweepTimeIdx--;
    beep(15);
    needDraw = true;
  }

  // advance the sweep (logarithmic, 20 Hz -> 5 kHz, then repeat)
  unsigned long now = millis();
  if (now - sweepLast >= 50) {
    unsigned long dt = now - sweepLast;
    sweepLast = now;
    if (sweepRun) {
      sweepFrac += (float)dt / (sweepSecs[sweepTimeIdx] * 1000.0);
      if (sweepFrac >= 1.0) sweepFrac = 0;
      float f = sweepStart * pow((float)sweepEnd / sweepStart, sweepFrac);
      sweepFreq = (uint16_t)(f + 0.5);
      applyFrequency(sweepFreq);
    }
    needDraw = true;
  }
}

void handlePresets() {
  if (evClick[B_WAVE] || evLong[B_WAVE]) {
    beep(40);
    enterScreen(SCR_MENU);
    return;
  }
  if (evRep[B_UP]) {
    presetSel = (presetSel == 0) ? PRESET_N - 1 : presetSel - 1;
    beep(15);
    needDraw = true;
  }
  if (evRep[B_DOWN]) {
    presetSel = (presetSel + 1) % PRESET_N;
    beep(15);
    needDraw = true;
  }
  if (evClick[B_STEP]) {
    freq = presets[presetSel];
    waveType = SINE;
    dirty = true;
    lastChange = millis();
    beep(60);
    enterScreen(SCR_GEN);
  }
}

void handleSettings() {
  if (evClick[B_WAVE] || evLong[B_WAVE]) {
    saveCfg();
    beep(40);
    enterScreen(SCR_MENU);
    return;
  }
  if (evRep[B_UP]) {
    setSel = (setSel == 0) ? SET_N - 1 : setSel - 1;
    beep(15);
    needDraw = true;
  }
  if (evRep[B_DOWN]) {
    setSel = (setSel + 1) % SET_N;
    beep(15);
    needDraw = true;
  }
  if (evClick[B_STEP]) {
    switch (setSel) {
      case 0: cfg.buzzer = !cfg.buzzer; break;
      case 1:
        cfg.bright = (cfg.bright + 1) % 4;
        applyBrightness();
        break;
      case 2: cfg.splash = !cfg.splash; break;
      case 3:  // Vcc calibration: 4.50 .. 5.30 V
        cfg.vcc += 50;
        if (cfg.vcc > 5300) cfg.vcc = 4500;
        break;
      default:  // reset everything
        defaultCfg();
        freq = cfg.freq;
        waveType = cfg.wave;
        stepIdx = cfg.stepIdx;
        duty = cfg.duty;
        applyDuty();
        applyBrightness();
        break;
    }
    saveCfg();
    beep(60);
    needDraw = true;
  }
}

void handleAbout() {
  if (evClick[B_WAVE] || evLong[B_WAVE] || evClick[B_STEP]) {
    beep(40);
    enterScreen(SCR_MENU);
  }
}

// ---------------- Arduino ----------------
void setup() {
  for (int i = 0; i < 256; i++)
    sineTable[i] = 127.5 + 127.5 * sin(2.0 * PI * i / 256.0);

  for (uint8_t i = 0; i < NB; i++) pinMode(btnPins[i], INPUT_PULLUP);
  pinMode(9, OUTPUT);
  pinMode(BUZZER, OUTPUT);
  digitalWrite(BUZZER, LOW);

  oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  Wire.setClock(400000);

  loadCfg();
  applyBrightness();

  // Timer1: 8-bit fast PWM on D9 (~62.5 kHz)
  TCCR1A = _BV(COM1A1) | _BV(WGM10);
  TCCR1B = _BV(WGM12) | _BV(CS10);

  // Timer2: 31250 Hz sample interrupt
  TCCR2A = _BV(WGM21);
  TCCR2B = _BV(CS21);
  OCR2A = 63;
  TIMSK2 = _BV(OCIE2A);

  if (cfg.splash) splashScreen();
  beep(100);
  enterScreen(SCR_MENU);
}

void loop() {
  scanButtons();

  if (buzzOff && millis() >= buzzOff) {
    digitalWrite(BUZZER, LOW);
    buzzOff = 0;
  }

  switch (screen) {
    case SCR_MENU: handleMenu(); break;
    case SCR_GEN: handleGenerator(); break;
    case SCR_SWEEP: handleSweep(); break;
    case SCR_PRESET: handlePresets(); break;
    case SCR_SET: handleSettings(); break;
    default: handleAbout(); break;
  }

  // auto-save generator settings 3 s after the last change
  if (dirty && millis() - lastChange > 3000) {
    saveCfg();
    dirty = false;
  }

  if (needDraw) {
    needDraw = false;
    drawScreen();
  }
}