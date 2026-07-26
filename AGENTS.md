# M5StickC Plus2 Development

Firmware for the M5StickC Plus2 (ESP32-PICO) using the Arduino framework and the
official `M5StickCPlus2` library (`StickCP2.*` API).

## Toolchain (installed on this machine)

- `arduino-cli` 1.4.1 (pacman `extra`), core `esp32:esp32@3.3.11`
- Board FQBN: `esp32:esp32:m5stack_stickc_plus2`
- Libraries: `M5StickCPlus2` + deps (M5Unified, M5GFX)
  - Examples: `~/Arduino/libraries/M5StickCPlus2/examples/`
- Device: CH9102F USB-serial at `/dev/ttyACM0`
- M5Burner v3 (factory firmware restore tool): `~/.local/share/M5Burner/`,
  launch via `~/.local/share/M5Burner/M5Burner`. Its launcher script was
  patched from Debian's `dialout` group to Arch's `uucp` — re-apply if
  reinstalled.

## Project layout

One sketch per app, in a folder whose name matches the `.ino` file
(Arduino requirement): `hello/hello.ino`.

## Hardware reference (`docs/`)

Official M5Stack docs, downloaded — read these instead of guessing pins:

- `docs/M5StickCPlus2_datasheet.txt` — text extract of the official doc
  (specs, full pin map, power on/off procedure). Grep this first.
- `docs/M5StickCPlus2_datasheet.pdf` — the original PDF (same content).
- `docs/Sch_M5StickC_Plus2_v0.5.pdf` — full schematics.

Key pin map: BtnA/B/C G37/G39/G35 · red LED + IR (shared) G19, LED via
`Power.setLed(0-255)` · buzzer G2
· mic SPM1423 (PDM) CLK G0 / DATA G34 · IMU MPU6886 + RTC BM8563 on I2C
SDA G21 / SCL G22 · TFT ST7789V2 MOSI G15 / CLK G13 / DC G14 / RST G12 /
CS G5 / BL G27 · power HOLD G4 · battery-voltage ADC G38 · Grove HY2.0-4P
G32/G33 + 5V/GND · external pins G0, G25, G26, G36, G32, G33.

## SDLC for an app

1. **Edit** the sketch. Use the `StickCP2.*` API (`Display`, `BtnA`, `Power`,
   `Imu`, ...); call `StickCP2.update()` every `loop()` or button states go stale.
2. **Compile** → verify: clean build, no errors.
   ```bash
   arduino-cli compile --fqbn esp32:esp32:m5stack_stickc_plus2 <sketch>
   ```
3. **Flash** → verify: `Hash of data verified` in output.
   ```bash
   arduino-cli upload -p /dev/ttyACM0 --fqbn esp32:esp32:m5stack_stickc_plus2 <sketch>
   ```
4. **Verify over serial.** Interactive two-way (default baud is 9600 — must pass 115200):
   ```bash
   arduino-cli monitor -p /dev/ttyACM0 -c baudrate=115200
   ```
   Scripted/agent reads (monitor quits on stdin EOF, so keep stdin open):
   ```bash
   timeout 10 sh -c 'sleep 30 | arduino-cli monitor -p /dev/ttyACM0 -c baudrate=115200'
   # or, receive-only:
   stty -F /dev/ttyACM0 115200 raw -echo && timeout 10 cat /dev/ttyACM0
   ```
   Round-trip test (sketch must read Serial, see `hello/hello.ino`):
   ```bash
   stty -F /dev/ttyACM0 115200 raw -echo && timeout 8 cat /dev/ttyACM0 > /tmp/rx.log &
   sleep 3; printf "ping\n" > /dev/ttyACM0; wait; cat /tmp/rx.log
   ```
5. **Verify on-device behavior.** The agent cannot see the screen or press
   buttons — always ask the user to confirm physical behavior before
   considering a change done.

**Done means:** compiles clean + flash hash verified + expected serial output
+ user confirms on-device behavior.

## Gotchas (learned the hard way — do not rediscover)

- **No AXP192 on this board — power keep-alive is the HOLD pin G4.** The
  Plus2 removed the PMIC (the StickC Plus had one), so `Power` APIs that
  read the AXP192 don't apply. After power-on or RTC wake, firmware must
  drive G4 HIGH or the device shuts back down; `StickCP2.begin()`
  (M5Unified) does this automatically, so only hand-manage G4 in raw
  ESP-IDF/early-boot code. Power off in firmware = G4 LOW (or
  `Power.powerOff()`). Battery voltage is read via the ADC on G38, not
  the PMIC.
- **IMU is MPU6886, not BMI270** (datasheet-confirmed; M5Unified
  autodetects it on the internal I2C bus, G21/G22).
- **No light sleep with the display on — the backlight flickers.** The
  ST7789 backlight is LEDC PWM on the APB clock, which is gated during
  light sleep on ESP32 classic; the PWM freezes mid-cycle and the screen
  visibly flashes with every sleep/wake. Idle with `delay()` + backlight
  dimming instead (see `battery_monitor`).
- **Always call `Serial.begin(115200)` in `setup()`. `StickCP2.begin()` does
  NOT start the UART (M5Unified's default `serial_baudrate = 0`), so `Serial`
  prints silently vanish otherwise.
- **`arduino-cli monitor` works, with two caveats.** (1) Its default baud is
  9600 — always pass `-c baudrate=115200`. (2) It quits before opening the port
  when stdin hits EOF — run it in a real terminal, or feed it `sleep N |` in
  scripts. DTR/RTS settings have no observable effect on this board.
- **Two-way serial needs firmware support.** Typing in a terminal does nothing
  unless the sketch reads `Serial` — see the echo handler in `hello/hello.ino`.
- **Fresh `/dev/ttyACM0` enumerations reset to 9600 baud.** Reading with
  plain `cat` before `stty` shows NUL/garbage — always set 115200 first.
- **Opening the serial port does not reset the board.** One-shot boot messages
  are missed — build a periodic heartbeat/log (every ~2s) into apps so serial
  verification works without a reset.
- **Serial permissions:** device is `root:uucp`. User `jabbslad` is in `uucp`,
  but shells started before the change need `sg uucp -c '<cmd>'` around
  upload/monitor commands.
