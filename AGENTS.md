# M5Stick development

Firmware for M5StickC Plus2 and M5StickS3 using Arduino, `M5Unified`, and `M5GFX`.

## Toolchain

- `arduino-cli` with the `esp32:esp32` core
- Libraries: `M5Unified` and `M5GFX`
- Plus2 FQBN: `esp32:esp32:m5stack_stickc_plus2`
- StickS3 FQBN/options: defined in `Makefile` (generic ESP32-S3, 8 MB flash, OPI PSRAM, native USB CDC)
- Typical device port: `/dev/ttyACM0`

## Layout

Each sketch is under `apps/<app>/<app>.ino`, as required by Arduino. Hardware references are under `docs/<board>/`.

## Workflow

1. Edit board-neutral sketches through the `M5.*` API and call `M5.update()` in every loop.
2. Compile all board/app combinations with `make test`.
3. Flash with `make upload BOARD=<plus2|sticks3> APP=<app> PORT=/dev/ttyACM0` and verify `Hash of data verified`.
4. Read serial at 115200. For scripted reads:
   ```bash
   stty -F /dev/ttyACM0 115200 raw -echo && timeout 10 cat /dev/ttyACM0
   ```
5. Ask the user to confirm screen, buttons, speaker, and other physical behavior that cannot be observed over serial.

Done means: both targets compile, the connected target flashes with a verified hash, expected serial output appears, and the user confirms on-device behavior.

## Shared API guidance

- Include `<M5Unified.h>`, initialize with `M5.begin(M5.config())`, and use `M5.Display`, `M5.BtnA`, `M5.BtnB`, `M5.Power`, and `M5.Speaker`.
- Use `M5.getBoard()` only for genuine hardware differences. Avoid duplicated per-board sketches.
- Always call `Serial.begin(115200)`; M5Unified does not enable serial by default.
- The serial device is typically `root:uucp`; use `sg uucp -c '<command>'` if the current shell lacks refreshed group membership.

## Plus2 notes

See `docs/m5stickc-plus2/` for the official datasheet and schematic.

- ESP32-PICO, 240×135 display, 200 mAh battery.
- No AXP192. Power hold is GPIO4; battery voltage is ADC GPIO38.
- MPU6886 IMU. Buttons A/B/C are GPIO37/39/35.
- Red LED and IR share GPIO19 and are controlled through `M5.Power.setLed()`.
- Do not use light sleep while the display is on: APB-gated LEDC causes visible backlight flicker.
- Opening serial does not reset the board; use periodic heartbeat output.

## StickS3 notes

See `docs/m5sticks3/README.md` and its official links.

- ESP32-S3-PICO-1-N8R8, 8 MB flash, 8 MB OPI PSRAM, 240×135 display, 250 mAh battery.
- M5PM1 power management, BMI270 IMU, ES8311 audio codec. Buttons A/B are GPIO11/12.
- No application status LED equivalent to the Plus2 red LED.
- USB serial is native CDC and may disconnect/re-enumerate on reset.
- To enter download mode, hold the side reset button for about two seconds and release when the internal green LED flashes.
- If a successful upload leaves the display blank, single-click reset to leave download mode and start the sketch.
- Do not guess pins; consult the official product page/schematic linked from `docs/m5sticks3/README.md`.
