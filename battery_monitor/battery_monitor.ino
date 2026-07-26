/**
 * battery_monitor.ino — graphical battery monitor for M5StickC Plus2
 *
 * Hardware notes (see docs/M5StickCPlus2_datasheet.txt):
 *  - No PMIC on this board: battery voltage comes from the ADC on G38
 *    (M5Unified: _batAdcCh = ADC1_GPIO38_CHANNEL, ratio 2.0).
 *  - No current sensor and no charge-status pin, so "charging" state and
 *    the time-to-empty estimate are inferred from the voltage trend over
 *    a sliding 20-minute window.
 *  - 200 mAh LiPo; level model matches M5Unified: linear 3300–4150 mV.
 *
 * Power saving (biggest levers on this board, no PMIC to help):
 *  - WiFi + BT explicitly off, CPU at 80 MHz
 *  - after 60 s without a button press: screen off (Display.sleep() =
 *    backlight off + ST7789 panel sleep) and the red LED breathes slowly
 *    as a "still alive" indicator; any button wakes the screen
 *  - NOTE: no light sleep — LEDC PWM runs on the APB clock, which is
 *    gated during light sleep on ESP32 classic, freezing the PWM
 *    mid-cycle (visibly flickers backlight/LED).
 *
 * Screen (240x135 landscape):
 *   header:  title + uptime
 *   main:    battery gauge with % | TIME LEFT / state / voltage
 *   bottom:  history graph of battery level over the last 20 min
 *
 * Serial: heartbeat every 2 s with all values (baud 115200).
 */

#include <M5StickCPlus2.h>
#include <WiFi.h>
#include <esp32-hal-bt.h>

namespace {

// ---- battery model (matches M5Unified's linear estimate) ----
constexpr float V_EMPTY     = 3300.0f;  // mV -> 0%
constexpr float V_FULL      = 4150.0f;  // mV -> 100%
constexpr float V_NEAR_FULL = 4180.0f;  // mV, ~full (typically on USB)

// ---- sampling ----
constexpr int      TICKS_SAMPLE = 5;     // 5 x 1s = trend resolution
constexpr int      TICKS_SERIAL = 2;     // 2 x 1s = heartbeat
constexpr int      HISTORY      = 240;   // 240 x 5s = 20 min window
constexpr float    EMA_ALPHA    = 0.25f; // voltage smoothing per 1s tick
constexpr float    SLOPE_TH     = 1.5f;  // mV/min dead-band (charge vs. discharge)
constexpr float    MIN_WIN_MIN  = 2.0f;  // need this much data before estimating

// ---- power saving ----
constexpr uint32_t SLICE_MS      = 200;  // idle quantum when screen is on (5 = 1 tick)
constexpr int      SLICES_PER_TICK = 5;
constexpr uint8_t  BRIGHT_ACTIVE = 100;
constexpr uint32_t IDLE_OFF_MS   = 60000;  // idle -> screen off + LED pulse
constexpr uint32_t PULSE_MS      = 4000;   // LED breathing period
constexpr uint32_t LED_STEP_MS   = 25;     // LED update cadence (~40 Hz)
constexpr uint8_t  LED_MAX       = 80;     // pulse peak brightness (0-255)

uint32_t histMs[HISTORY];
float    histMv[HISTORY];
int      histHead = 0, histCount = 0;

float    vEma = 0;
uint32_t lastActivity = 0;
bool     screenOn = true;

enum class State { Measuring, Discharging, Charging, Steady, Full };
State gState = State::Measuring;
float gSlopeMvMin = 0;   // + charging / - discharging
float gEtaMin = -1;      // minutes until empty, -1 = unknown

LGFX_Sprite canvas(&StickCP2.Display);

int pctFromMv(float mv) {
  int pct = (int)((mv - V_EMPTY) * 100.0f / (V_FULL - V_EMPTY));
  return pct < 0 ? 0 : (pct > 100 ? 100 : pct);
}

uint16_t levelColor(int pct) {
  if (pct > 50) return TFT_GREEN;
  if (pct > 20) return TFT_YELLOW;
  return TFT_RED;
}

const char* stateName(State s) {
  switch (s) {
    case State::Discharging: return "Discharging";
    case State::Charging:    return "Charging";
    case State::Steady:      return "Steady";
    case State::Full:        return "Full";
    default:                 return "Measuring";
  }
}

uint16_t stateColor(State s, int pct) {
  switch (s) {
    case State::Charging:    return TFT_CYAN;
    case State::Full:        return TFT_GREEN;
    case State::Discharging: return levelColor(pct);
    default:                 return TFT_LIGHTGREY;
  }
}

void fmtEta(float minutes, char* out, size_t n) {
  if      (minutes < 0)    snprintf(out, n, "--");
  else if (minutes < 1)    snprintf(out, n, "<1 min");
  else if (minutes > 1440) snprintf(out, n, ">24 h");
  else {
    int m = (int)(minutes + 0.5f);
    if (m >= 60) snprintf(out, n, "%dh %02dm", m / 60, m % 60);
    else         snprintf(out, n, "%d min", m);
  }
}

void pushSample(uint32_t now, float mv) {
  histMs[histHead] = now;
  histMv[histHead] = mv;
  histHead = (histHead + 1) % HISTORY;
  if (histCount < HISTORY) histCount++;
}

// k = 0..histCount-1, oldest -> newest
int histIdx(int k) {
  return (histCount < HISTORY) ? k : (histHead + k) % HISTORY;
}

void updateEstimate() {
  if (histCount < 2) { gState = State::Measuring; gEtaMin = -1; return; }
  int newest = histIdx(histCount - 1);
  int oldest = histIdx(0);
  float dtMin = (histMs[newest] - histMs[oldest]) / 60000.0f;
  if (dtMin < MIN_WIN_MIN) { gState = State::Measuring; gEtaMin = -1; return; }

  gSlopeMvMin = (histMv[newest] - histMv[oldest]) / dtMin;

  if (vEma >= V_NEAR_FULL && gSlopeMvMin > -SLOPE_TH) {
    gState = State::Full; gEtaMin = -1;
  } else if (gSlopeMvMin > SLOPE_TH) {
    gState = State::Charging; gEtaMin = -1;
  } else if (gSlopeMvMin < -SLOPE_TH) {
    gState = State::Discharging;
    gEtaMin = (vEma - V_EMPTY) / -gSlopeMvMin;
  } else {
    gState = State::Steady; gEtaMin = -1;
  }
}

void draw(uint32_t now) {
  int  pct = pctFromMv(vEma);
  char buf[32];

  canvas.fillScreen(TFT_BLACK);

  // ---- header ----
  canvas.fillRect(0, 0, 240, 16, TFT_NAVY);
  canvas.setTextDatum(top_left);
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString("BATTERY MONITOR", 6, 0);
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(top_right);
  snprintf(buf, sizeof(buf), "up %lum%02lus", now / 60000, (now / 1000) % 60);
  canvas.drawString(buf, 234, 4);

  // ---- battery gauge ----
  const int bx = 10, by = 24, bw = 100, bh = 52;
  canvas.drawRect(bx, by, bw, bh, TFT_WHITE);
  canvas.drawRect(bx + 1, by + 1, bw - 2, bh - 2, TFT_WHITE);
  canvas.fillRect(bx + bw, by + 16, 7, bh - 32, TFT_WHITE);  // nub
  canvas.fillRect(bx + 3, by + 3, (bw - 6) * pct / 100, bh - 6, levelColor(pct));
  canvas.setFont(&fonts::Orbitron_Light_24);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString(String(pct) + "%", bx + bw / 2, by + bh / 2);

  canvas.drawLine(126, 22, 126, 80, TFT_DARKGREY);

  // ---- right column ----
  canvas.setTextDatum(top_left);
  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(TFT_LIGHTGREY);
  canvas.drawString("TIME LEFT", 132, 22);

  canvas.setFont(&fonts::Font4);
  canvas.setTextColor(TFT_WHITE);
  fmtEta(gEtaMin, buf, sizeof(buf));
  canvas.drawString(buf, 132, 30);

  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(stateColor(gState, pct));
  canvas.drawString(stateName(gState), 132, 60);

  canvas.setTextColor(TFT_WHITE);
  snprintf(buf, sizeof(buf), "%d mV", (int)(vEma + 0.5f));
  canvas.drawString(buf, 132, 76);

  // ---- history graph ----
  const int gx0 = 6, gy0 = 90, gx1 = 234, gy1 = 132;
  canvas.drawRect(gx0, gy0, gx1 - gx0 + 1, gy1 - gy0 + 1, TFT_DARKGREY);
  uint16_t gridCol = canvas.color565(0, 40, 0);
  for (int p = 25; p < 100; p += 25) {
    int y = gy1 - (gy1 - gy0) * p / 100;
    canvas.drawLine(gx0 + 1, y, gx1 - 1, y, gridCol);
  }

  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(top_right);
  canvas.setTextColor(TFT_LIGHTGREY);
  if (gState == State::Measuring) {
    canvas.drawString("...", gx1 - 3, gy0 + 3);
  } else {
    snprintf(buf, sizeof(buf), "%+.1f %%/h",
             gSlopeMvMin * 60.0f * 100.0f / (V_FULL - V_EMPTY));
    canvas.drawString(buf, gx1 - 3, gy0 + 3);
  }

  if (histCount >= 2) {
    uint16_t lineCol = (gState == State::Charging) ? TFT_CYAN : TFT_GREEN;
    float step = (float)(gx1 - gx0 - 2) / (HISTORY - 1);
    for (int k = 1; k < histCount; k++) {
      float x0 = gx1 - 1 - (histCount - k)     * step;
      float x1 = gx1 - 1 - (histCount - 1 - k) * step;
      int   y0 = gy1 - 1 - pctFromMv(histMv[histIdx(k - 1)]) * (gy1 - gy0 - 2) / 100;
      int   y1 = gy1 - 1 - pctFromMv(histMv[histIdx(k)])     * (gy1 - gy0 - 2) / 100;
      canvas.drawLine((int)x0, y0, (int)x1, y1, lineCol);
    }
  }

  canvas.pushSprite(0, 0);
}

// One 1 Hz tick: read voltage, update model, log, redraw (if screen on).
void tick(uint32_t now, int tickCount, bool doDraw) {
  int mv = StickCP2.Power.getBatteryVoltage();
  vEma += EMA_ALPHA * (mv - vEma);

  if (tickCount % TICKS_SAMPLE == 0) {
    pushSample(now, vEma);
    updateEstimate();
  }

  if (tickCount % TICKS_SERIAL == 0) {
    char eta[16];
    fmtEta(gEtaMin, eta, sizeof(eta));
    Serial.printf("BATT mv=%d ema=%.0f pct=%d state=%s slope=%+.2f mV/min eta=%s scr=%s\n",
                  mv, vEma, pctFromMv(vEma), stateName(gState), gSlopeMvMin, eta,
                  screenOn ? "on" : "off");
    Serial.flush();  // UART FIFO must drain before idle
  }

  if (doDraw) draw(now);
}

}  // namespace

void setup() {
  auto cfg = M5.config();
  StickCP2.begin(cfg);
  Serial.begin(115200);  // StickCP2.begin() does NOT start the UART

  // Power saving: radios off, slow CPU (1 Hz UI needs almost nothing).
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  if (btStarted()) btStop();
  setCpuFrequencyMhz(80);

  StickCP2.Display.setRotation(1);  // 240x135 landscape
  StickCP2.Display.setBrightness(BRIGHT_ACTIVE);
  canvas.createSprite(StickCP2.Display.width(), StickCP2.Display.height());
  canvas.setTextWrap(false);

  vEma = StickCP2.Power.getBatteryVoltage();
  pushSample(millis(), vEma);

  Serial.println("battery_monitor: vbat from ADC G38, 20 min trend window,");
  Serial.println("state & ETA inferred from voltage slope (no PMIC on board).");
  Serial.println("power: WiFi/BT off, 80 MHz, screen off + LED pulse @60s idle");
  Serial.flush();
}

void loop() {
  uint32_t now = millis();
  StickCP2.update();

  // Any button press = activity: wake/keep the screen on.
  if (StickCP2.BtnA.wasPressed() || StickCP2.BtnB.wasPressed() ||
      M5.BtnPWR.wasPressed()) {
    lastActivity = now;
  }

  bool wantOn = (now - lastActivity <= IDLE_OFF_MS);
  if (wantOn != screenOn) {
    screenOn = wantOn;
    if (screenOn) {
      StickCP2.Display.wakeup();      // panel sleep-out + brightness back to 100
      StickCP2.Power.setLed(0);       // LED only pulses while screen is off
      draw(now);                      // refresh immediately
    } else {
      StickCP2.Display.sleep();       // backlight off + ST7789 panel sleep
    }
  }

  static int slice = 0, tickCount = 0;

  if (screenOn) {
    if (++slice >= SLICES_PER_TICK) {
      slice = 0;
      tick(now, ++tickCount, true);
    }
    uint32_t spent = millis() - now;
    if (spent < SLICE_MS) delay(SLICE_MS - spent);
  } else {
    // Screen off: red LED breathes slowly as a "still alive" indicator.
    // (LED is on G19, shared with the IR emitter; no light sleep here so
    // the LEDC PWM runs smoothly.)
    float phase = (now % PULSE_MS) / (float)PULSE_MS;
    float s = sinf(phase * 2.0f * PI);
    StickCP2.Power.setLed((uint8_t)((s * 0.5f + 0.5f) * LED_MAX));

    if (++slice >= (int)(1000 / LED_STEP_MS)) {
      slice = 0;
      tick(now, ++tickCount, false);
    }
    uint32_t spent = millis() - now;
    if (spent < LED_STEP_MS) delay(LED_STEP_MS - spent);
  }
}
