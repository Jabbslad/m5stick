/**
 * pomodoro.ino — pomodoro timer with a cute blinking tomato
 *
 * Hardware:
 *  - Built-in speaker via M5.Speaker.tone()
 *  - Plus2 red LED flashes with the alarm (StickS3 has no status LED)
 *  - 240x135 landscape ST7789; everything drawn with M5GFX primitives
 *
 * Buttons:
 *  - BtnA: SETUP +5 min (long-press -5) · RUNNING/PAUSED pause/resume
 *  - BtnB: SETUP start · RUNNING/PAUSED stop · DONE dismiss
 *
 * States: SETUP -> RUNNING <-> PAUSED -> DONE -> SETUP
 * Serial: heartbeat every 2 s (baud 115200).
 */

#include <M5Unified.h>
#include <WiFi.h>
#include <esp32-hal-bt.h>

namespace {

constexpr uint8_t  BRIGHT       = 100;
constexpr uint32_t MIN_SET_MIN  = 5;
constexpr uint32_t MAX_SET_MIN  = 60;
constexpr uint32_t SET_STEP_MIN = 5;
constexpr uint32_t LONGPRESS_MS = 800;

// tomato geometry (left half of the screen)
constexpr int CX = 58, CY = 62;

uint16_t cBody, cDark, cLight, cLeaf, cStem, cCheek;

enum class PomoState { Setup, Running, Paused, Done };
enum class EyeMode   { Open, Closed, Happy };

PomoState gState = PomoState::Setup;
uint32_t setMin     = 25;
uint32_t endMs      = 0;   // Running: millis() at which timer expires
uint32_t remainMs   = 0;   // Paused: frozen remaining time
bool     longHandled = false;

uint32_t nextBlinkMs = 3000;
uint32_t blinkEndMs  = 0;

uint32_t nextBeepMs  = 0;
int      beepIdx     = 3;

LGFX_Sprite canvas(&M5.Display);

void setStatusLed(uint8_t brightness) {
  if (M5.getBoard() == m5::board_t::board_M5StickCPlus2) {
    M5.Power.setLed(brightness);
  }
}

uint32_t totalMs() { return setMin * 60000UL; }

uint32_t remaining(uint32_t now) {
  switch (gState) {
    case PomoState::Setup:   return totalMs();
    case PomoState::Running: return (now < endMs) ? (endMs - now) : 0;
    case PomoState::Paused:  return remainMs;
    default:                 return 0;
  }
}

const char* stateLabel() {
  switch (gState) {
    case PomoState::Setup:   return "SET MINUTES";
    case PomoState::Running: return "WORK";
    case PomoState::Paused:  return "PAUSED";
    default:                 return "DONE!";
  }
}

uint16_t stateColor() {
  switch (gState) {
    case PomoState::Setup:   return TFT_YELLOW;
    case PomoState::Running: return TFT_GREEN;
    case PomoState::Paused:  return TFT_ORANGE;
    default:                 return TFT_RED;
  }
}

const char* hintText() {
  switch (gState) {
    case PomoState::Setup:   return "A:+5min (hold -5)  B:start";
    case PomoState::Running: return "A:pause   B:stop";
    case PomoState::Paused:  return "A:resume  B:stop";
    default:                 return "press any button";
  }
}

// ---------------- tomato ----------------

void drawTomato(EyeMode eye) {
  // body
  canvas.fillEllipse(CX, CY + 4, 36, 31, cBody);
  canvas.drawEllipse(CX, CY + 4, 36, 31, cDark);
  canvas.fillEllipse(CX - 13, CY - 9, 8, 5, cLight);  // highlight

  // calyx + stem
  canvas.fillRoundRect(CX - 2, CY - 40, 5, 12, 2, cStem);
  canvas.fillTriangle(CX, CY - 26, CX - 26, CY - 18, CX - 8, CY - 13, cLeaf);
  canvas.fillTriangle(CX, CY - 26, CX + 26, CY - 18, CX + 8, CY - 13, cLeaf);
  canvas.fillTriangle(CX, CY - 27, CX - 13, CY - 31, CX - 3, CY - 15, cLeaf);
  canvas.fillTriangle(CX, CY - 27, CX + 13, CY - 31, CX + 3, CY - 15, cLeaf);
  canvas.fillEllipse(CX, CY - 24, 10, 5, cLeaf);

  // cheeks
  canvas.fillEllipse(CX - 19, CY + 10, 5, 3, cCheek);
  canvas.fillEllipse(CX + 19, CY + 10, 5, 3, cCheek);

  // eyes
  const int exL = CX - 11, exR = CX + 11, ey = CY - 2;
  if (eye == EyeMode::Open) {
    for (int ex : {exL, exR}) {
      canvas.fillEllipse(ex, ey, 6, 7, TFT_WHITE);
      canvas.fillCircle(ex, ey + 1, 3, TFT_BLACK);
      canvas.fillCircle(ex - 1, ey, 1, TFT_WHITE);  // sparkle
    }
  } else if (eye == EyeMode::Closed) {
    for (int ex : {exL, exR})
      canvas.drawArc(ex, ey + 1, 4, 6, 15, 165, cDark);    // "u" lash line
  } else {  // Happy
    for (int ex : {exL, exR})
      canvas.drawArc(ex, ey + 3, 4, 6, 195, 345, TFT_BLACK);  // "^" eyes
  }

  // smile (bigger when happy)
  if (eye == EyeMode::Happy)
    canvas.drawArc(CX, CY + 6, 10, 12, 15, 165, cDark);
  else
    canvas.drawArc(CX, CY + 6, 8, 10, 25, 155, cDark);
}

// ---------------- screen ----------------

void draw(uint32_t now) {
  canvas.fillScreen(TFT_BLACK);

  EyeMode eye = EyeMode::Open;
  if (gState == PomoState::Done)       eye = EyeMode::Happy;
  else if (gState == PomoState::Paused) eye = EyeMode::Closed;
  else if (now < blinkEndMs)           eye = EyeMode::Closed;
  drawTomato(eye);

  // right column: state label + big time
  canvas.setTextDatum(top_center);
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(stateColor());
  canvas.drawString(stateLabel(), 170, 26);

  char tbuf[8];
  uint32_t secs = (remaining(now) + 999) / 1000;
  snprintf(tbuf, sizeof(tbuf), "%02u:%02u", secs / 60, secs % 60);
  canvas.setFont(&fonts::Font7);
  canvas.setTextSize(1);
  float tw = canvas.textWidth(tbuf);
  if (tw > 126) canvas.setTextSize(126.0f / tw);  // shrink to fit column
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString(tbuf, 170, 62);
  canvas.setTextSize(1);

  // progress bar (fraction elapsed)
  float frac = 0;
  if (gState == PomoState::Running || gState == PomoState::Paused)
    frac = 1.0f - (float)remaining(now) / totalMs();
  else if (gState == PomoState::Done)
    frac = 1.0f;
  canvas.drawRoundRect(8, 100, 224, 8, 3, TFT_DARKGREY);
  if (frac > 0)
    canvas.fillRoundRect(9, 101, (int)(222 * frac), 6, 3, cBody);

  // button hints
  canvas.setFont(&fonts::Font2);
  canvas.setTextDatum(top_center);
  canvas.setTextColor(TFT_LIGHTGREY);
  canvas.drawString(hintText(), 120, 114);

  canvas.pushSprite(0, 0);
}

// ---------------- alarm ----------------

void updateAlarm(uint32_t now) {
  if (now >= nextBeepMs) {           // restart chirp every 2 s
    nextBeepMs = now + 2000;
    beepIdx = 0;
  }
  if (beepIdx < 3 && now - (nextBeepMs - 2000) >= (uint32_t)beepIdx * 180) {
    M5.Speaker.tone(2093 + beepIdx * 400, 120);  // rising 3-note chirp
    beepIdx++;
  }
  setStatusLed(((now / 125) & 1) ? 120 : 0);  // fast blink on Plus2
}

}  // namespace

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);  // M5.begin() does NOT start the UART

  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  if (btStarted()) btStop();
  setCpuFrequencyMhz(80);

  cBody  = canvas.color565(228, 59, 46);
  cDark  = canvas.color565(150, 30, 25);
  cLight = canvas.color565(250, 130, 110);
  cLeaf  = canvas.color565(76, 160, 64);
  cStem  = canvas.color565(40, 110, 45);
  cCheek = canvas.color565(250, 150, 150);

  M5.Display.setRotation(1);  // 240x135 landscape
  M5.Display.setBrightness(BRIGHT);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  canvas.setTextWrap(false);
  M5.Speaker.setVolume(200);

  Serial.println("pomodoro: A=+5min(hold -5)/pause  B=start/stop");
}

void loop() {
  uint32_t now = millis();
  M5.update();

  // ---- buttons ----
  bool aClick = false, aLong = false;
  if (M5.BtnA.pressedFor(LONGPRESS_MS)) {
    if (!longHandled) { longHandled = true; aLong = true; }
  }
  if (M5.BtnA.wasReleased()) {
    if (!longHandled) aClick = true;
    longHandled = false;
  }

  bool bClick = M5.BtnB.wasPressed();
  bool pwrClick = M5.BtnPWR.wasPressed();

  switch (gState) {
    case PomoState::Setup:
      if (aClick) { setMin += SET_STEP_MIN; if (setMin > MAX_SET_MIN) setMin = MIN_SET_MIN; }
      if (aLong)  { setMin = (setMin <= MIN_SET_MIN) ? MAX_SET_MIN : setMin - SET_STEP_MIN; }
      if (bClick) {
        endMs = now + totalMs();
        gState = PomoState::Running;
        M5.Speaker.tone(1500, 60);
      }
      break;

    case PomoState::Running:
      if (aClick) {
        remainMs = (now < endMs) ? endMs - now : 0;
        gState = PomoState::Paused;
        M5.Speaker.tone(1200, 60);
      }
      if (bClick) gState = PomoState::Setup;
      break;

    case PomoState::Paused:
      if (aClick) {
        endMs = now + remainMs;
        gState = PomoState::Running;
        M5.Speaker.tone(1500, 60);
      }
      if (bClick) gState = PomoState::Setup;
      break;

    case PomoState::Done:
      if (aClick || bClick || pwrClick || M5.BtnA.wasPressed() ||
          M5.BtnB.wasPressed()) {
        M5.Speaker.stop();
        setStatusLed(0);
        gState = PomoState::Setup;
      }
      break;
  }

  // ---- timer expiry ----
  if (gState == PomoState::Running && now >= endMs) {
    gState = PomoState::Done;
    nextBeepMs = 0;
    beepIdx = 3;
  }

  if (gState == PomoState::Done) updateAlarm(now);

  // ---- blinking (Open eyes, close ~150 ms every 2.6-4.6 s) ----
  if (now >= nextBlinkMs) {
    blinkEndMs = now + 150;
    nextBlinkMs = now + random(2600, 4600);
  }

  // ---- redraw ~20 fps ----
  static uint32_t lastDraw = 0;
  if (now - lastDraw >= 50) {
    lastDraw = now;
    draw(now);
  }

  // ---- serial heartbeat ----
  static uint32_t lastLog = 0;
  if (now - lastLog >= 2000) {
    lastLog = now;
    const char* names[] = {"SETUP", "RUNNING", "PAUSED", "DONE"};
    Serial.printf("POMO state=%s set=%umin remain=%us\n", names[(int)gState],
                  setMin, remaining(now) / 1000);
    Serial.flush();
  }

  delay(10);
}
