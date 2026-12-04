# IMU Cube — ESP32-S3-Touch-LCD-1.83

ESP-IDF C app for the [Waveshare ESP32-S3-Touch-LCD-1.83](https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.83).
Reads the onboard **QMI8658** IMU and draws a colored 3D cube on the **ST7789P** 240×284 display that tracks board orientation.

No VS Code required — pure CLI with ESP-IDF.

## Hardware

| Part | Details |
|------|---------|
| MCU | ESP32-S3R8, 16 MB flash, 8 MB OPI PSRAM |
| Display | 1.83" 240×284 ST7789P (SPI) |
| IMU | QMI8658 6-axis (I2C) |
| Button | BOOT (GPIO0) resets yaw |

## Setup ESP-IDF (once)

```bash
# Prerequisites (Ubuntu/Debian)
sudo apt-get install -y git wget flex bison gperf python3 python3-pip \
  python3-venv cmake ninja-build ccache libffi-dev libssl-dev dfu-util libusb-1.0-0

# Clone ESP-IDF (v5.5.x matches Waveshare examples)
mkdir -p ~/esp && cd ~/esp
git clone -b v5.5.2 --recursive https://github.com/espressif/esp-idf.git
cd esp-idf
./install.sh esp32s3
. ./export.sh
```

On this machine ESP-IDF is under `/mnt/Dev2/esp/esp-idf`.

## Build & flash

```bash
cd /mnt/Dev2/esp32-c6/imu_cube
. /mnt/Dev2/esp/esp-idf/export.sh

idf.py set-target esp32s3
idf.py build
idf.py -p /dev/ttyACM0 flash monitor
```

Replace `/dev/ttyACM0` with your serial port (`ls /dev/ttyACM* /dev/ttyUSB*`).

Useful shortcuts:

```bash
idf.py build flash monitor   # after port is set once via -p
idf.py menuconfig            # optional tuning
```

Exit the serial monitor with `Ctrl+]`.

## Controls

- Tilt the board — the cube follows pitch/roll from a complementary filter (accel + gyro).
- Spin around Z — yaw integrates from the gyro (drifts over time).
- Press **BOOT** — reset yaw to 0°.

## Project layout

```
imu_cube/
  main/main.c          # BSP display + QMI8658 + render loop
  main/imu_fusion.c    # complementary filter
  main/cube3d.c        # perspective cube on LVGL canvas
  sdkconfig.defaults   # S3 / 16MB flash / OPI PSRAM
  partitions.csv
```

Uses Waveshare managed components:

- `waveshare/esp32_s3_touch_lcd_1_83`
- `waveshare/qmi8658`
- `lvgl/lvgl` ^9.2
