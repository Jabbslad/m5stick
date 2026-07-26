#include <M5StickCPlus2.h>

int pressCount = 0;

void setup() {
  Serial.begin(115200);

  auto cfg = M5.config();
  StickCP2.begin(cfg);

  Serial.println("M5StickC Plus2 booted");

  StickCP2.Display.setRotation(1);
  StickCP2.Display.fillScreen(BLACK);
  StickCP2.Display.setTextSize(2);
  StickCP2.Display.setTextColor(GREEN);
  StickCP2.Display.setCursor(10, 10);
  StickCP2.Display.println("Hello from");
  StickCP2.Display.println("M5StickC");
  StickCP2.Display.println("Plus2!");
  StickCP2.Display.setTextSize(1);
  StickCP2.Display.setCursor(10, 110);
  StickCP2.Display.println("Press BtnA (top button)");
}

void loop() {
  StickCP2.update();

  static uint32_t lastBeat = 0;
  if (millis() - lastBeat > 2000) {
    lastBeat = millis();
    Serial.printf("alive: %lus, battery: %dmV\n", millis() / 1000,
                  StickCP2.Power.getBatteryVoltage());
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

  if (StickCP2.BtnA.wasPressed()) {
    pressCount++;
    Serial.printf("Button A pressed %d time(s)\n", pressCount);
    StickCP2.Display.fillRect(0, 60, 240, 40, BLACK);
    StickCP2.Display.setTextSize(3);
    StickCP2.Display.setCursor(10, 65);
    StickCP2.Display.printf("Count: %d", pressCount);
  }

  delay(10);
}