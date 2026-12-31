# Decent Core2 on macOS

Use [the Core2 demo](../README.md#try-the-demo) for current UI work. Use [record and replay](../README.md#record-and-replay-shots) to investigate real shot data offline. This guide covers the Mac live client and earlier comparison screens.

Run commands from the repository root. You need CMake 3.24 or newer, SDL2 and a C++17 compiler. Install Xcode Command Line Tools and run `brew install cmake sdl2`. CMake downloads LVGL 9.3.0 from GitHub on the first build and verifies its SHA-256 checksum. Builds live under `.pio/kitchen-mac/`.

## Live control

**`./dev live TABLET_IP` sends commands to the machine on tap.** Use `TABLET_IP:PORT` to override port 8080. Grant macOS local network access. The local HTTP API uses neither authentication nor encryption. Use a trusted network.

The **Decent | Echte Maschine** window initially reads the tablet workflow. It leaves local demo recipes untouched. There is no automatic tare or heartbeat on startup. Simulation keys are disabled. Press 0 to reset the window size or Esc to close without sending a command.

1. When the machine sleeps, tap **Aufwecken**. Preparation appears when Decaid reports an active state. After five seconds without machine data the Mac reports an error and retries automatically. `idle` is the reported state and carries no independent temperature guarantee.
2. Tap **Bohnen** to open the scale or switch to manual entry. Readings older than two seconds expire. **Tara** tares a connected scale with fresh data. Negative readings can be displayed. Only positive weights up to 99.9 g can become the dose.
3. Tap the profile name to open the list loaded from Decaid. Page with the arrows. **Stopp** edits the ratio or grams. Decaid receives the computed weight. The Mac treats a loaded yield as fixed because the original entry mode is unknown.
4. Selecting a profile, tapping **Gewicht nutzen** or confirming a yield sends the edit in idle or heating states. Recipe controls are locked in other states. With a ratio, a dose edit also sends the recalculated target. A fixed target stays unchanged. Intermediate edits and the back arrow send nothing. Rapid edits are queued in order. Reload from the tablet after conflicts or errors. Verify ambiguous results on the tablet. The display alone cannot guarantee an automatic stop, especially without a scale.
5. Start and stop the shot at the machine. The graph opens on `espresso`. Green shows pressure up to 12 bar, blue flow up to 12 ml/s, yellow weight up to the greater of 40 g and 110% of target, and red group temperature up to 110 °C. Time starts when the Mac detects the shot. The graph keeps up to 301 samples at roughly five samples per second. After the shot, tap **Zur Auswahl** to leave the graph.
6. Tap the power icon while idle to put the machine to sleep.

### Water, steam and rinse

**Wasser** and **Dampf** open settings. Start and stop dispensing at the machine. The display switches automatically for `hotWater`, `steam`, `flush` and `steamRinse`. Elapsed time starts at detection and includes pauses. The overview returns afterwards.

- **Wasser** sets temperature (50–95 °C) and volume (1–250 ml). During dispensing, the display separates the current scale reading in grams from the initial volume. Temperature is a setpoint. The DE1 lacks a reliable outlet temperature reading. Decaid's [hot water controller](https://github.com/decentespresso/decaid/blob/main/lib/src/controllers/hot_water_sequencer.dart) uses the target at scale-stop activation. Check a changed volume limit on the next dispense.
- **Dampf** sets flow (0.4–2.5 ml/s) and time limit (1–255 s). During steaming, the display shows reported steam temperature and elapsed time.
- **Spuelen** shows elapsed time and current machine flow. A steam rinse has its own label.

Edits to a setting accumulate for 250 ms. Yellow numbers are pending. The client sends only changed fields and checks the workflow response even if you leave the page. Confirmation applies to the tablet workflow. The machine may apply the setting later.

### Automatic weighing

The scale indicator is green for fresh data, yellow for a connected scale without fresh data and red without a confirmed connection. Wi-Fi and battery refer to the Mac. The Wi-Fi symbol is white when a network is detected and gray otherwise. Battery level appears on battery power.

1. Place an empty cup on the scale. In the Mac live client, tap **Bohnen** twice in the same spot within 350 ms. The first tap opens the scale, the second requests tare. Wait for zero. The [Core2 and Mac demo](../README.md#dose-and-yield) use a 450 ms window.
2. Add beans. Stability requires at least 1 g, five samples over at least 700 ms and a spread of at most 0.2 g. After adding more beans, wait for stability again.
3. Lift at **Stabil**. Gripping can temporarily raise the load. The first unloaded sample must arrive within 650 ms of the last stable reading. The removal check can finish later. At least three readings over 300 ms at or below +0.3 g confirm the lift. A negative reading followed by zero counts. The dose stays visible during the check. A ratio also updates the yield.
4. Cancel to stop weighing. Before the first stable dose, gaps reset the stability window. The intended behavior is to reject a missing zero, scale disconnection, a gap longer than one second after stability, a shot starting or an unstable lift. The timeout is 90 seconds. See [issue #3](https://github.com/beyama/Decent-Core2/issues/3) for the refill edge case. These thresholds are experimental.

### Profiles and confirmation

Both clients poll slots 0–2 of `GET /api/v1/store/streamline-app/favorite-profiles` about every 15 seconds. They match by profile ID and show original titles. Remaining profiles fill empty, unknown or duplicate slots. Weight stop uses `context.targetYield`. Individual profile steps can control pressure or flow.

A matching PUT response displays **Vom Tablet gelesen**. Incomplete or contradictory responses should trigger a workflow GET. Background polling continues. See [issue #2](https://github.com/beyama/Decent-Core2/issues/2) for incomplete profile acknowledgements and [issue #1](https://github.com/beyama/Decent-Core2/issues/1) for a stale target after a failed edit. Check the tablet before relying on a disputed value.

At shot start the client captures the active recipe for comparison with a new entry from `GET /api/v1/shots?limit=1&order=desc`. **Protokoll stimmt** means the profile identifier, dose and target match. The stop reason appears separately. Profile parameter changes may change the identifier. Missing entries or identifiers prevent comparison. This check covers neither actual yield nor firmware behavior.

## Legacy comparison modes

Run `./dev offline`. After waking, you can edit during warm-up. Press **U** for the ready overview. Initial settings are Classic, 16 g and 1:2. After each finished shot, the simulator saves profile, dose and ratio or fixed yield to `.pio/kitchen-mac/last-recipe.txt`. Early stops retain the configured target. Edits without a shot leave the saved recipe unchanged.

- **Dosis** shows the dose source and opens the scale. Tap **Tara** to zero it. Simulate 16 g, use arrow keys or adjust by 0.1 g. **Gewicht nutzen** accepts the reading.
- **Manuell** offers 14, 16, 18 and 20 g. Fine-tune with ± or tap the number to enter 0.1–99.9 g. **OK** returns to the manual view. Confirm with **Gewicht nutzen** or discard with the back arrow.
- Edit **Profil** and **Stopp** directly. A ratio recalculates yield when the dose changes. **Neuer Bezug** retains the last settings. The power icon returns to sleep.

| Key | Action |
| --- | --- |
| 1 / 2 / 3 | Reset to sleeping, heating or preparation |
| 4 / 5 | Simulate unreachable tablet or disconnected machine. Retry returns to sleep. |
| F | Start the morning flow with a cold machine |
| U | Jump to free selection with the machine ready |
| G | Toggle the guided flow |
| Up / Down | Simulate 18 g or 16 g |
| Space | Simulate the machine button to start or stop early |
| 0 / Esc | Reset to 320 × 240 or close |

In the morning flow, **Aufwecken** opens weighing after 1.2 seconds. Heating continues for six seconds. Change the profile while weighing, setting yield or reviewing the summary without losing edits. Tap **Weiter** after a positive reading. Choose a ratio or switch to fixed weight and confirm with **Ausgabemenge festlegen**. Use the summary cards to edit. Space starts a shot once heating finishes. The profile locks during the shot. A new shot or sleep retains the profile and target mode for the session. Weigh the dose again.

In the guided flow, begin with a blank recipe. Weigh and choose a profile in either order. The next missing input opens automatically. A changed dose requires ratio confirmation again.

## API and verification

The [Decaid API](https://github.com/decentespresso/decaid/blob/main/doc/Api.md) describes `GET /api/v1/profiles` and `/api/v1/workflow`. Live measurements arrive on `/ws/v1/scale/snapshot` and `/ws/v1/machine/snapshot`.

Run `./dev test` locally and `./dev check` for the [full checks](../AGENTS.md#reproduce-and-verify). Automated network traffic stays on loopback. Test images appear in `.pio/kitchen-mac/`. For a requested read-only live check, run the built `kitchen --probe TABLET_IP` from a temporary directory using the binary's absolute path. It reads for six seconds and writes `live.bmp` in the current directory.
