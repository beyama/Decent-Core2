# Favorites and battery experiments

**Status: design notes.** The Mac demo stores profile IDs locally. The Core2 stores its own selection in NVS, blanks the backlight when idle and powers off on battery after the final timeout. The [current controls](../README.md#power) are implemented. The synchronization and sleep experiments below are proposals.

## Shared preferences

[Decaid's key-value store](https://github.com/decentespresso/decaid/blob/main/doc/Api.md#key-value-store) runs on the tablet. A dedicated `decent-core2` namespace would keep local preferences separate from the read-only `streamline-app/favorite-profiles` entry. Check the installed Decaid version before attempting writes.

| Route under `/api/v1/store/decent-core2` | Proposed use |
| --- | --- |
| GET | List keys |
| GET with `?full=1` | Fetch values and use ETag and If-None-Match on subsequent requests |
| GET /profile-ids | Load ordered stable profile IDs |
| POST /profile-ids | Save an explicit selection change |
| DELETE /profile-ids | Reset the selection |

Potential additional keys are `ratios-tenths` with `[15, 20, 25, 30, 80, 140]` and `doses-tenths-g` with `[80, 160, 180, 240]`. Separate keys prevent a dose edit from overwriting another client's profile selection. Keep credentials out of the store. Read back an uncertain write. A connection failure must never upload an empty list.

Make tablet synchronization optional. Cache confirmed values locally, skip unknown IDs and show all profiles if no valid favorites remain. Keep brightness and timeouts device-specific.

## Pauses of 30 to 45 minutes

The [Core2 v1.3](https://docs.m5stack.com/en/core/Core2_v1.3) has a nominal 500 mAh battery. The firmware starts the backlight at 140 before applying preferences, reads touch every 8 ms, delays 4 ms in the main loop and polls the workflow about every two seconds.

| Idle interval | Proposed experiment |
| --- | --- |
| 30 seconds | Dim the backlight and restore it on touch |
| 2 minutes | Blank the display, retain Wi-Fi and machine stream, wake on machine activity or touch and consume the wake tap |
| 45 minutes or machine asleep for 2 minutes | If enabled, shut down networking and enter deep sleep only when idle with no pending edits |

Keep the device awake during weighing, shots, steam, water, rinsing, setup and transfers. Exclude routine packets from user activity. Initially disable deep sleep on USB power. The overview power button continues to control the espresso machine.

Test Wi-Fi modem sleep first, then automatic light sleep with suitable build settings. Try longer idle delays and fewer redraws. Keep workflow polling compatible with the six-second editing lockout. [Deep sleep](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/sleep_modes.html) drops the connection. To catch every shot started on the machine, defer deep sleep until the machine sleeps.

## Wake and measurement plan

M5Unified 0.3.2 maps Core2 GPIO 39 to the FT6336U interrupt. In `src/utility/Power_Class.inl`, `deepSleep` uses a low wake level. Wait for touch release and an inactive interrupt line. Start with `M5.Power.deepSleep(60ULL * 1000000, true)` for a fallback timer. Once verified, try `M5.Power.deepSleep()`. Passing zero for the time prevents sleep in this version. On wake, reconnect Wi-Fi and Decaid, consume the wake tap and reload the recipe without resending commands.

1. Measure battery current with the display bright, dimmed, off with Wi-Fi active, and in deep sleep. USB charging skews the reading. Integrate radio peaks over several minutes per state.
2. Test ten touch wakes and ten timer wakes. Record wake cause, time to a current overview, spurious wakes and accidental actions.
3. Repeat a 45-minute session with three shots. Check that the graph appears immediately from connected idle. Sum average current times hours for each state to estimate mAh.
4. Saving 50 mA for 40 minutes saves about 33 mAh. Actual runtime depends on usable battery capacity and total board current.

## Could one charge last a week?

Assume one 45-minute session daily, with five minutes at 150 mA and 40 minutes of connected idle at 40 mA. That uses 39.2 mAh per day. For the remaining 23 hours and 15 minutes, a seven-day budget allows about 1.39 mA at 500 mAh or 0.77 mA with a 20% reserve.

A user of an older Core2 reported [2.6 mA in deep sleep with touch and timer](https://forum.m5stack.com/topic/2505/light-deep-sleep-example/17) and [0.263 mA powered off with AXP and RTC](https://forum.m5stack.com/topic/2505/light-deep-sleep-example/3). These are illustrative inputs. Measurements on the v1.3 with this firmware are still pending.

| After the session | Daily idle use | Days at 400 mAh | Days at 500 mAh |
| --- | ---: | ---: | ---: |
| Deep sleep with touch and timer at 2.6 mA | 60.5 mAh | 4.0 | 5.0 |
| Power off with RTC at 0.263 mA | 6.1 mAh | 8.8 | 11.0 |

For a week-long target, try keeping the connection during the session and powering off when the machine sleeps. Wake via the side button or RTC. For touch wake, try a short deep sleep before power-off. Measure the entire interval until shutdown. Restarting a 45-minute timer after every shot extends connected time beyond the example.
