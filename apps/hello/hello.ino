#include <M5Unified.h>

int pressCount = 0;

const char* boardName() {
  return M5.getBoard() == m5::board_t::board_M5StickS3
             ? "M5StickS3"
             : "M5StickC Plus2";
}

void setup() {
  Serial.begin(115200);

  auto cfg = M5.config();
  M5.begin(cfg);

  Serial.printf("%s booted\n", boardName());

  M5.Display.setRotation(1);
  M5.Display.fillScreen(BLACK);
  M5.Display.setTextSize(2);
  M5.Display.setTextColor(GREEN);
  M5.Display.setCursor(10, 10);
  M5.Display.println("Hello from");
  M5.Display.println(boardName());
  M5.Display.setTextSize(1);
  M5.Display.setCursor(10, 110);
  M5.Display.println("Press BtnA (top button)");
}

void loop() {
  M5.update();

  static uint32_t lastBeat = 0;
  if (millis() - lastBeat > 2000) {
    lastBeat = millis();
    Serial.printf("alive: %lus, battery: %dmV\n", millis() / 1000,
                  M5.Power.getBatteryVoltage());
  }

  // Two-way serial: echo received lines back
  static String cmd;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (cmd.length() > 0) {
        Serial.printf("echo: %s\n", cmd.c_str());
        cmd = "";
      }
    } else {
      cmd += c;
    }
  }

  if (M5.BtnA.wasPressed()) {
    pressCount++;
    Serial.printf("Button A pressed %d time(s)\n", pressCount);
    M5.Display.fillRect(0, 60, 240, 40, BLACK);
    M5.Display.setTextSize(3);
    M5.Display.setCursor(10, 65);
    M5.Display.printf("Count: %d", pressCount);
  }

  delay(10);
}