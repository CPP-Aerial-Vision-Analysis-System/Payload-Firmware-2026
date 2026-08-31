# Payload Firmware 2026

PlatformIO firmware for the payload flight computer.

## Active firmware

The firmware that PlatformIO builds and uploads lives in `src/main.cpp`.
Hardware checkout sketches and older firmware variants live in `examples/` so
they do not get confused with the active flight image.

Current target:

- Board: ESP32-S3-MINI-1
- PlatformIO env: `esp32-s3-devkitm-1`
- Arduino options matched in `platformio.ini`: native USB mode and USB CDC on boot
- IMU: Adafruit LSM6DSO32 over I2C

## Common commands

```sh
pio run
pio run -t upload
pio device monitor
```

## Repository layout

- `src/main.cpp` - active payload flight firmware
- `examples/hardware-checks/` - standalone servo, IMU, and snag-wire checkout sketches
- `examples/flight-variants/` - older or alternate flight firmware approaches
- `docs/` - schematics and hardware reference files
- `test/` - reserved for PlatformIO unit/integration tests
- `backup/` - preserved debugging snapshots
