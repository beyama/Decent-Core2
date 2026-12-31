# Working on Decent Core2

Work from the repository root on `main`. Check `git status -sb` before editing and preserve existing work. The local `prototype` branch preserves the original Mac prototype and connection test. The standalone [probe](probe/README.md) is only for that earlier hardware test.

## Language

Reply in the user's language. Write repository content and GitHub contributions in English, including documentation, code comments, test names, CLI help, commits, issues, replies, PRs and reviews. Translate the intent of German dictation into idiomatic English. Keep literal UI labels, diagnostics and protocol fields accurate when quoting them. Treat UI localization as a separate task.

## Choose a workflow

| Task | Start here |
| --- | --- |
| UI iteration | Run `./dev demo` in the foreground with a short tool wait. Leave the window open for the user. Esc closes it. Restart after edits to load the new build. Use `ui::startLive()` for the shared flow. `./dev offline` is for legacy comparisons. |
| Shot graph, timing or missing data | Follow the [recording and replay guide](README.md#record-and-replay-shots). Start with an existing local file or a synthetic case in `sim/replay_test.py`. |
| Joint recording session | When agreed with the user, run `./dev record`. Wait for the first machine frame, capture idle time before and after the shot, then stop with Ctrl+C. The user starts and stops the shot. Verify the file with `./dev replay-test FILE`. |
| Live control | Only run `./dev live` when explicitly requested. Taps send commands immediately. Automated network tests use loopback only. |
| Weighing abort or workflow conflict | Start [USB diagnostics](README.md#usb-diagnostics) before reproducing it. Use `./dev monitor --weighing` or `./dev monitor --workflow`. |
| Hardware validation | `./dev flash [PORT]` replaces firmware. Specify the Core2 port if several devices are attached. `./dev status [PORT]` checks serial and touch support. USB may reset the board. Verify colors, text, touch targets and gestures on the display. |

Keep recordings, build output, local addresses and credentials out of Git. Use `./dev help` for command syntax.

## Reproduce and verify

1. Read the relevant issue and its comments. Identify the observable failure and expected behavior. For a regression, reproduce it in a focused test before fixing it.
2. For graph changes compare the same recording and timestamp before and after. Save the first image separately because the second run overwrites it. Replay counts page transitions. Inspect the trace itself for gaps. The Mac cannot observe a Core2-only Wi-Fi outage.
3. For tablet behavior, check [Streamline shot boundaries](https://github.com/decentespresso/streamline-js/blob/cb1b3faf3c74be37e940cb005cf06a0220c5c14c/src/modules/app.js#L1098-L1154), [chart timing](https://github.com/decentespresso/streamline-js/blob/cb1b3faf3c74be37e940cb005cf06a0220c5c14c/src/modules/chart.js#L841-L910) and [Decaid shot states](https://github.com/decentespresso/decaid/blob/f7c967c5f70b6401306eb026bd15fd024b9709b2/lib/src/controllers/shot_sequencer.dart#L580-L691). These are pinned references. Compare against the installed version and observed frames.
4. Run `./dev test` for headless Mac tests. Use `./dev check` for integration changes and full verification. It adds the loopback client and recorder tests, firmware build and Core2 protocol tests. Report what passed, what remains unverified and whether hardware was involved.

## Where to change code

- Shared 320 × 240 LVGL widgets, events and hit targets live in `src/ui/ui.cpp`, `live.inc`, `modes.inc` and `controls.inc`. Test interactions in `sim/main.cpp`. Mouse and keyboard enter there, touch and sensor buttons in `src/main.cpp`.
- Pair `src/ui/weighing.h` with `sim/weighing_test.cpp`. Gripping the cup can briefly increase the load before lift-off.
- `src/ui/decaid.h` defines snapshots and commands. `src/demo.cpp` simulates both platforms without network access. The Mac client uses `sim/decaid.mm` and `sim/session*.inc`. Test it in `sim/live_test.py`.
- On Core2, `src/network.cpp` owns Wi-Fi and mode selection, `src/ui/setup.cpp` owns setup, and `src/decaid.cpp` handles Decaid. Pair `src/protocol.h` with `sim/protocol_test.cpp`.
- `include/lv_conf.h` selects 32-bit color on Mac and RGB565 on Core2. Keep the LVGL pool in PSRAM and the transfer buffer in internal RAM. For uint16_t transfers to M5GFX, use `setSwapBytes(true)` exactly once. Avoid a second swap in the flush callback.

## Agent skills

### Issue tracker

For specs, tickets, dependencies and publication, follow [GitHub Issues](docs/agents/issue-tracker.md) for `beyama/Decent-Core2`.

### Triage labels

For triage and assignment, use the [five label roles](docs/agents/triage-labels.md).

### Domain docs

For terminology and architecture decisions, follow the [single-context layout](docs/agents/domain.md) shared by Mac and Core2.
