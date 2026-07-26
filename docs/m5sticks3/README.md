# M5StickS3 hardware reference

Official product page: <https://docs.m5stack.com/en/core/StickS3>

- SoC: ESP32-S3-PICO-1-N8R8, 8 MB flash, 8 MB OPI PSRAM
- Display: ST7789P3, 135 × 240
- Buttons: A GPIO11, B GPIO12
- Battery: 250 mAh, managed by M5PM1
- IMU: BMI270
- Audio: ES8311 codec, MEMS microphone, AW8737 speaker amplifier
- Internal I2C: SDA GPIO47, SCL GPIO48
- Grove: GPIO9/GPIO10
- IR: TX GPIO46, RX GPIO42

Arduino support uses `M5Unified` and `M5GFX`. With the generic ESP32-S3 target, use QIO flash, 8 MB flash, the `default_8MB` partition table, OPI PSRAM, hardware USB CDC, and USB CDC on boot.

The StickS3 has no application-controlled status LED equivalent to the Plus2 red LED. Its power/reset button behavior is handled separately from buttons A and B.

## Local references

Official hardware references are stored here so they remain available offline:

- `StickS3_schematic_v0.6.pdf` / `.txt` — StickS3 schematic
- `M5PM1_datasheet_EN.pdf` / `.txt` — power-management controller
- `BMI270_datasheet.pdf` / `.txt` — IMU
- `ES8311_datasheet.pdf` / `.txt` — audio codec
- `ESP32-S3_technical_reference_manual_EN.pdf` — ESP32-S3 SoC reference (PDF only because its text extract would add 5.6 MB)

Online documentation:

- [StickS3 product page](https://docs.m5stack.com/en/core/StickS3)
- [Arduino compile/upload guide](https://docs.m5stack.com/en/arduino/m5sticks3/program)
- [Battery API example](https://docs.m5stack.com/en/arduino/m5sticks3/battery)
