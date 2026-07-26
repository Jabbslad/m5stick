# M5Stick apps

Arduino firmware for both the **M5StickC Plus2** and **M5StickS3**, built on the shared `M5Unified` API.

## Layout

- `apps/` — board-neutral Arduino sketches
- `docs/m5stickc-plus2/` — Plus2 hardware references
- `docs/m5sticks3/` — StickS3 hardware notes and references
- `Makefile` — reproducible compile, upload, and monitor commands

## Requirements

- `arduino-cli`
- Espressif ESP32 core (`esp32:esp32`)
- Arduino libraries `M5Unified` and `M5GFX`

The StickS3 uses the generic ESP32-S3 Dev Module target because the current Espressif core does not provide a named StickS3 board. The Makefile supplies the official 8 MB flash, 8 MB OPI PSRAM, and native USB CDC settings.

## Build

```bash
make compile BOARD=plus2 APP=hello
make compile BOARD=sticks3 APP=hello
make test                          # compile every app for both boards
```

Available apps: `hello`, `battery_monitor`, and `pomodoro`.

## Upload and monitor

```bash
make upload BOARD=sticks3 APP=hello PORT=/dev/ttyACM0
make monitor PORT=/dev/ttyACM0
```

StickS3 download mode: hold the side reset button for about two seconds and release it when the internal green LED flashes. The USB device may re-enumerate after upload, so re-check the port with `arduino-cli board list` if needed. If the display remains blank after a successful upload, single-click reset to leave download mode and start the sketch.

The serial baud rate is 115200. Opening the Plus2 serial port does not reset it, so its periodic heartbeat is the reliable verification signal. On Arch Linux, run upload/monitor commands through `sg uucp -c '…'` if the current shell predates membership in the device's `uucp` group.
