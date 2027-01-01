# Decent Core2

A touch interface for Decent espresso machines on the M5Stack Core2 v1.3, with a desktop demo for Linux and macOS. The Core2 talks to [Decaid](https://github.com/decentespresso/decaid) on your tablet over Wi-Fi. The Core2 and the demo share a 320 × 240 interface built with LVGL 9.3.0. The current controls are in German.

[Try the demo](#try-the-demo) · [Record and replay shots](#record-and-replay-shots) · [Install firmware](#install-firmware) · [Connect to Decaid](#connect-to-decaid) · [Development](#development)

## Platform support

| Task | Ubuntu 24.04 | macOS |
| --- | --- | --- |
| Desktop demo, UI development and headless tests | Yes | Yes |
| Build, flash and monitor the Core2 over USB | Yes | Yes |
| Desktop live control, recording, replay and legacy UI | Unavailable | Yes |

The [desktop Decaid client](sim/decaid.mm) uses Apple's Foundation for HTTP, WebSockets and JSON, and CoreWLAN for Wi-Fi status. The recorder, offline replay and earlier UI designs currently share that executable. Once flashed, the [Core2 client](src/decaid.cpp) talks to the tablet directly. No computer is needed.

## Try the demo

Run commands from the repository root. The demo needs a C++17 compiler, CMake 3.24 or newer, SDL2 and Python 3.

**Ubuntu 24.04**

```sh
sudo apt-get update
sudo apt-get install build-essential cmake libsdl2-dev python3-venv
./dev demo
```

On a headless runner or an SSH session without a display, use `./dev test` instead of `./dev demo`.

**macOS** with Xcode Command Line Tools and Homebrew

```sh
brew install cmake sdl2
./dev demo
```

The first build downloads LVGL. Each launch builds the simulator and runs the tests. The demo works without a tablet, machine or USB cable. Press Esc to close the window and restart after code changes.

1. Tap **Aufwecken** to wake the simulated machine. During the three-second warm-up you can change the profile, dose and target.
2. Double-tap **Bohnen** to tare and weigh automatically. Wait for zero, then let the demo simulate 16 g and lift the cup after five seconds. To try it yourself, press **B** after zero, wait for **Stabil**, then press **C**. The dose is accepted on lift-off.
3. Tap **Stopp**, choose a ratio or switch to **Gramm** for a fixed yield. Confirm at the bottom.
4. Once warm, press **B** on the overview to simulate a shot. Tap **Zur Auswahl** after the shot. Swipe up from the small bottom handle to reopen the last graph in this session.

| Keyboard | Core2 sensor below the display | Warm overview | Scale |
| --- | --- | --- | --- |
| A | Left | Hot water | 16 g |
| B | Center | Espresso with graph | 18 g |
| C | Right | Steam | Lift cup |

In the water, rinse or steam view, any of these buttons starts the selected simulation. During dispensing, any button stops it. These shortcuts apply only in demo mode.

## Record and replay shots

**macOS only.** Use this workflow to investigate a graph that restarts or loses a trace. **Recording is read-only.** On the same network as the tablet, run `./dev record TABLET_IP`. Both `record` and `live` accept an optional port. They look for the tablet address in the command argument, then `DECAID_HOST`, then `.pio/tablet`.

1. Wait for the first machine state in the terminal. Capture a few seconds of idle time.
2. Start and stop one or more shots at the machine. Note when a problem appears and which traces are affected on the Core2.
3. Wait a few seconds after the machine returns to idle. Press Ctrl+C. Check the machine frame count and use the printed path in place of `FILE` below.

| Command | What to look for |
| --- | --- |
| `./dev replay FILE` | Watch the shared graph offline. Space pauses or resumes, Right steps 200 ms, 1/2/4 select speed and Esc closes the window. |
| `./dev replay-test FILE` | Inspect page transitions without a window. The counters `shots`, `finished` and `offline` count entries into those views. Compare them with what you observed. |
| `./dev replay-test FILE 12500` | Inspect the graph 12.5 seconds after **recording start**. Copy `.pio/kitchen-mac/fixture-replay-12500.bmp` before rerunning at the same time. |

The shot page opens during preparation. The timer and traces start on the first `preinfusion` or `pouring` frame and use machine timestamps when available. At `pouringDone` the graph freezes, but the weight readout continues to follow the scale until the machine returns to idle. The yellow trace shows grams. The time below the graph marks the right edge of the axis.

A successful replay means the file could be played. A trace can still disappear without a page transition. Replay uses a virtual clock based on when the Mac received each event. A network interruption specific to the Core2 may be absent. Replay covers the Mac client and shared graph. It does not simulate touches, profile selection, shot log verification or device hardware.

Recordings stay under `.pio/recordings/`. Each JSONL row contains elapsed `ms`, event `kind` and `data`. The recorder reads machine and scale snapshots, polls machine state and workflow via GET, and keeps selected measurements, available source timestamps, state, dose and target. It replaces the profile title with `Replay`. Keep real captures private. Use [synthetic examples](sim/replay_test.py) for permanent tests.

## Install firmware

Install PlatformIO Core for firmware builds and USB tools. On Ubuntu with the packages above, use the same PlatformIO version as CI.

```sh
python3 -m venv .pio/venv
.pio/venv/bin/python -m pip install platformio==6.1.18
export PIO="$PWD/.pio/venv/bin/pio"
./dev check
```

Set `PIO` again in new shells if using this environment. Otherwise the CLI looks for `~/.platformio/penv/bin/pio`, then `pio` on your PATH. The USB tools use pyserial from the PlatformIO environment.

Connect the Core2 with a data cable. Run `"$PIO" device list` if you set `PIO` above, or `pio device list` with PlatformIO on your PATH. Check the port before flashing. On Linux your account needs read and write access to the serial device.

- `./dev build` builds the Core2 firmware.
- `./dev flash` replaces the program over USB. With multiple ports, specify the Core2 port explicitly. Examples are `./dev flash /dev/ttyUSB0` on Linux and `./dev flash /dev/cu.usbserial-XYZ` on macOS.
- `./dev status` checks the mode, serial response and touch support. USB can reset the board.
- `./dev fast` optionally installs esptool in a local environment. After a full upload, subsequent flashes can transfer changed blocks. Use `./dev flash --full` after swapping boards on the same port.

## Tank indicator

During heating and idle, the overview shows estimated tank contents. The wave rises as the tank fills. Red means below 250 mL, yellow means 250–500 mL and green means above 500 mL. After a low reading the color stays red until 300 mL or yellow until the estimate exceeds 550 mL. Some water may be unavailable for brewing. The indicator never blocks a command or predicts whether a drink will finish.

A grey **?** means the current connection has no valid reading yet. Sleep or loss of the machine or tank connection clears the estimate. The first valid report counts even if Decaid cached it. A silent sensor can leave an old reading visible indefinitely. The indicator disappears when Decaid confirms automatic refill.

In the desktop and Core2 demos, tap **Aufwecken** to see the unknown state. Once idle, tap the power button and wake again. Each wake shows the next state in sequence, cycling through unknown, red, yellow and green.

## Connect to Decaid

**Live controls send commands immediately.** Wake, sleep, tare, profile, dose, yield, water, steam and rinse settings go to Decaid. Start and stop espresso, hot water, steam and rinsing at the machine. Use a trusted network. Decaid uses local HTTP and WebSocket connections.

1. On first boot the Core2 scans for 2.4 GHz networks. Use the arrows to page through them. Tap the tablet address at the top center to enter a private IPv4 address. The firmware uses port 8080 and takes its build-time default from `.pio/tablet` when present.
2. Select a network, enter the password and tap **OK**. **ABC** changes case, **123** shows digits and symbols, and **#+=** shows more symbols. Open networks and passwords of 8–63 printable ASCII characters are supported.
3. The last character remains visible for one second. Tap the password field or eye to reveal the entry. Tap again or wait 15 seconds without input to hide it. Scroll long entries horizontally.
4. After a successful connection the Core2 replaces the saved Wi-Fi details and restarts. The network name, password and changed tablet address are stored in ESP32 NVS without additional encryption.

The Core2 retries lost connections. Hold the center sensor below the display for 1.2 seconds to reopen setup. **Live starten** uses saved Wi-Fi. **Demo** simulates the machine until the next restart. Switching modes restarts only the Core2.

### Connection diagnostics

`./dev status` reports scale connectivity and sample age separately in `SCALE`. The `LINK` line includes machine data age in milliseconds, successful and failed fallback polls since boot, signal strength and rinse duration. The Core2 polls machine state separately from workflow and shot history when the stream stalls. Initial connection can take up to 12 seconds. During operation, machine data expires after five seconds for display and three seconds for commands.

After six seconds without a valid workflow, the overview keeps the last confirmed recipe and displays **Letzte Werte / aktualisiere ...**. Editing stays locked until a valid response arrives.

## Core2 and desktop demo controls

### Dose and yield

- Tap **Bohnen** once to open the scale after a short delay. Double-tap that card or the open scale reading for automatic weighing. The second touch must begin within 450 ms of the first release. After tare the scale must reach zero. Before the first stable dose, a sample gap restarts stability detection. The overall timeout is 90 seconds.
- **Bohnen → Manuell** offers 8, 16, 18 and 24 g. Tap ± for 0.1 g steps, hold for repeated 0.5 g steps, or tap the number for a keypad.
- **Stopp** shows the ratio above the target weight. For a fixed yield, the displayed ratio is calculated from yield and dose and rounded to one decimal place. The editor opens on ratios. At 16 g the presets 1.5, 2, 2.5, 3, 8 and 14 give 24, 32, 40, 48, 128 and 224 g. Use ± for fine adjustment or **Gramm** for a fixed weight. Only the bottom button confirms the target.

### Control center

On the overview or while the machine sleeps, drag down from the status bar past halfway and release. This leaves a sleeping machine asleep. Swipe up or tap the arrow to close.

- The scale icon is white for fresh readings, amber when connected without fresh readings and red when the connection is unconfirmed. The digits on the icon are symbolic. If readings stop, the Core2 checks `GET /api/v1/scale/info` and renews the stream as needed. This check never tares the scale.
- **Wasser** stays on the overview. **Dampf** and **Spuelen** appear in the control center while the machine is awake. Rinse duration ranges from 1 to 60 seconds in one-second steps. After 250 ms without changes the client updates only [`rinseData.duration`](https://github.com/decentespresso/decaid/blob/main/lib/src/models/data/workflow.dart). Editing is disabled if the field is missing. Changing the setting does not start a rinse.
- **Profilfavoriten** lists available profiles, including six examples in the demo. Page with the arrows and tap to mark profiles. The picker shows marked profiles in selection order. Switch with **Favoriten** or **Alle**. With no local selection, all profiles appear with the first three Streamline favorites first, refreshed about every 15 seconds. Remaining profiles follow Decaid order. The client keeps IDs and titles in memory and fetches the selected profile individually for the workflow.
- **Helligkeit** adjusts brightness from 10 to 100% in steps of ten. The Core2 starts at 60%. It saves brightness, timeouts and separate demo and live favorites in NVS. On both Linux and macOS the demo stores `demo-settings.txt` and `demo-favorites.txt` in the build directory, currently named `.pio/kitchen-mac/`.

### Power

**Erweitert → Energie** sets the idle intervals. Defaults are 30 seconds to dim, two minutes to blank the display and 45 minutes to power off. The arrows keep them in order. The timer runs on the idle overview, after a shot and while the machine sleeps. The first tap wakes a blank display. When the machine sleeps, one swipe from the top can open the control center.

USB power keeps the Core2 running with its backlight off. On battery, the final timeout powers down the board. Restart with the side button. In the desktop demo, **P** simulates that button. The window title shows the power state. The demo keeps session state and sends no machine commands. See the [power and storage experiments](sim/konzept.md) for proposed changes.

## USB diagnostics

Connect the Core2 and start the monitor before reproducing a problem. Opening USB can reset the board. Wait for the overview to return. The monitor asks the board for status every two seconds and prints events as they happen. It sends no commands to the tablet. Press Ctrl+C to stop.

```sh
./dev monitor
./dev monitor --weighing
./dev monitor --workflow
```

Append a serial port if multiple boards are connected. To keep a local trace, use `./dev monitor | tee .pio/monitor.log`. Filter a saved trace with `python3 tools/monitor.py --workflow - < .pio/monitor.log`.

- **WEIGH** reports phase changes and stop reasons. `gapMs` measures time between readings processed by the UI or time since the last reading on abort. `ageMs` is the age of the latest scale sample. `grams` is the current reading, `lastGrams` is the previous sample processed by the UI and `dose10` is the stored dose in tenths of a gram. Check `sample_gap`, `unstable_lift` and `scale_disconnected` separately.
- **WORKFLOW** shows HTTP results and cumulative command time in milliseconds. Attempt 0 checks the PUT response. Attempts 1 and 2 check GET responses. On a check line, the recipe and setting flags indicate field presence, not the values. Compare `idMatch`, `titleMatch`, `complete` and `confirmed` if **Vom Tablet neu laden** appears.
- **CORE2**, **LINK**, **SCALE** and **DECAID** provide board and connection status. Event timestamps use board uptime. No profile names, addresses or credentials are needed.

## Development

- `./dev test` runs the headless demo, Wi-Fi setup and weighing tests. `./dev check` adds the firmware build and Core2 protocol tests. On macOS, the suite also covers the legacy simulator, replay and the Decaid client and recorder on loopback.
- [CI](.github/workflows/ci.yml) runs `./dev check` on Ubuntu 24.04. To use a registered Ubuntu runner for trusted builds on main, set the repository variable `RUNNER` to its label. Pull requests use GitHub-hosted runners. Run the full suite locally on macOS for Mac client changes.
- On macOS, `./dev offline` opens earlier designs. `./dev live TABLET_IP` opens the [Mac client](sim/README.md#live-control) with direct machine controls.
- See [AGENTS.md](AGENTS.md) for the development workflow and `./dev help` for all commands. Write contributions and issues in English.

## License

The project uses the [MIT License](LICENSE). Dependencies retain their respective licenses.
