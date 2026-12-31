# Core2 connection probe

This standalone PlatformIO project tests the M5Stack Core2 v1.3 display, touch, Wi-Fi and the path through the Decaid tablet to the espresso machine. The tablet exposes the REST API. The probe uses M5Unified and M5GFX, with no LVGL, machine controls or persistent Wi-Fi setup. For the current application, use the [root project](../README.md).

## Build and test

Start at the repository root. You need PlatformIO, a C++11 compiler and pyserial, which is included in PlatformIO's Python environment.

```sh
cd probe
pio run
test/run.sh
python3 -B test/setup_test.py
```

The first build installs M5Unified and ArduinoJson. Tests run without the board or machine. The configuration follows the [M5Stack documentation](https://docs.m5stack.com/en/core/Core2_v1.3) with USB uploads at 230400 baud.

## Run on hardware

1. Start Decaid on the tablet. Use the same trusted local network for both devices. The Core2 uses 2.4 GHz.
2. In `probe/`, find the USB port with `pio device list`. Back up factory firmware before the first flash. `pio run -t upload --upload-port PORT` replaces the program on the device.
3. Close serial monitors and run `python3 setup_usb.py PORT TABLET_IP`. On macOS you can use `~/.platformio/penv/bin/python`. A typical port is `/dev/cu.usbserial-...`. Enter the network name and password at the prompts. The firmware keeps them in RAM. Repeat this step after every restart.
4. The first test starts after setup. Tap the bottom button to repeat it. Before setup, the button counts touches.

The display shows the last result. A separate task sends two GET requests per test on port 8080, without heartbeats, machine commands or redirects.

| Path | Result |
| --- | --- |
| `/api/v1/webui/server/status` | Web UI `serving` flag and latency |
| `/api/v1/machine/state` | `state.state` and `state.substate`, a plain state or a disconnected machine |

At 115200 baud, send `PROBE?` on its own line for display size, touch availability, PSRAM and detected motion sensor. `REPORT?` adds touch count and last connection status. Both queries read only the Core2.

## Incremental uploads

From `probe/`, optionally create a separate esptool environment.

```sh
python3 -m venv .pio/fast
.pio/fast/bin/python -m pip install esptool==5.7.0
./upload.sh PORT
```

The first run installs the full firmware through PlatformIO. Subsequent runs compare the application image with the last successful upload on that port. With an unchanged partition table and bootloader, esptool transfers changed 4 KiB sectors and verifies the result. Offset `0x10000` belongs to the `default_16MB.csv` layout. Use `./upload.sh PORT --full` after swapping boards, changing layouts or installing other firmware. Re-enter Wi-Fi details after restart.

To select a PlatformIO installation, run `PIO=~/.platformio/penv/bin/pio ./upload.sh PORT`.

## Initial hardware observations

One Core2 v1.3 reported 320 × 240 pixels, touch and BMI270. The first web UI and machine requests returned HTTP 200 in 574 and 38 ms respectively. A second run triggered by touch took 276 and 50 ms. The machine remained in `sleeping / idle`.

With a prebuilt image, the initial upload took about 38 seconds at 230400 baud. Changing the title font affected three 4 KiB sectors. The incremental build took about 6.6 seconds and uploading the prebuilt change with verification and restart took about 6.8 seconds. Larger edits can affect more sectors.
