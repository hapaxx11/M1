---
name: hardware-state-mgmt
description: Async/non-blocking RTOS best practices and hardware state-management lifecycles for the SI4463 radio, ESP32 coprocessor, NFC worker, IR hardware, Read Raw scene (TIM1), and the home-screen backlight. Load when touching radio/NFC/IR lifecycle, scene TX/RX flows, or diagnosing "works in tool X but not tool Y" bugs.
---

# Async RTOS & Hardware State Management

> Extracted from CLAUDE.md Architecture Rules. Load when writing or fixing
> code that owns a hardware lifecycle (radio, ESP32, NFC, IR, Read Raw, backlight).

### Async / Non-Blocking RTOS Best Practices

> **For every new feature or refactor, prefer event-driven / non-blocking patterns
> over blocking patterns wherever the hardware permits.  Reach for a blocking
> delegate only when the alternative is significantly more complex AND the
> blocking duration is bounded and short.  When in doubt, design for async.**

This is the canonical RTOS hygiene rule for the M1 codebase.  It is independent of —
and takes precedence over — the "Blocking delegate" wrapper pattern documented in the
[Scene-Based Application Architecture](../ui-scene-architecture/SKILL.md#scene-based-application-architecture)
section (in the `ui-scene-architecture` skill).  That section describes how *existing*
legacy event-loops are integrated
into scenes; **new code should not add new blocking delegates** without justification.

#### Why async/non-blocking

The M1 main task is a single FreeRTOS task that owns the UI, button input, the
event queue (`main_q_hdl`), and most module dispatch.  When a scene handler blocks
this task:

- **The scene `draw()` callback stops running** — no animation, no live status,
  no progress indicator.  The display freezes on the last frame drawn before the
  block began.
- **`Q_EVENT_KEYPAD` events queue up but are not processed**, so BACK does not
  cancel mid-operation and the user must wait for the blocking call to return.
- **Other periodic work stalls** — battery indicator refresh, RGB LED state
  machine, LCD inactivity saver — all share the main task.
- **Hardware completion ISRs that post events become irrelevant** — the events
  sit in `main_q_hdl` until the blocking code finally calls `xQueueReceive` (or
  the blocking code has its own private receive loop, in which case the *outer*
  scene loop is starved instead).

Async patterns avoid every one of these symptoms.

#### The canonical async pattern

For any hardware operation that finishes via an interrupt (DMA TC, timer expire,
GPIO edge, SPI completion):

1. **In the ISR**: post a typed event to `main_q_hdl` using `xQueueSendFromISR`
   and yield with `portYIELD_FROM_ISR(xHigherPriorityTaskWoken)`.  Do **not** call
   any non-ISR-safe FreeRTOS API, do **not** touch heap allocations, do **not**
   `printf`.  Existing canonical example: `TIM1_UP_IRQHandler` in
   `m1_csrc/m1_int_hdl.c` posts `Q_EVENT_SUBGHZ_TX` on DMA completion.

2. **In the scene `on_event` handler**: handle the new event type.  Update scene
   state, set `app->need_redraw = true` if visible state changed, and return.
   Never block waiting for a *second* completion — chain by re-arming the
   hardware and returning, so the next completion event flows through the same
   handler.

3. **In the scene `draw()`**: render based on `app->raw_state` (or equivalent).
   The scene manager calls `draw()` on its draw tick (≥5 fps), so animations
   advance naturally as long as the main task is not blocked.

4. **Resource cleanup**: ownership of any heap allocation, temp file, or peripheral
   that outlives the *start* call must be released by the *completion* event
   handler, not by the caller of the start function.  A common bug is freeing a
   DMA source buffer in the caller while the DMA is still mid-transfer.

5. **Cancellation**: a BACK event in the scene handler must call a synchronous
   `_abort()` function that disables the timer / DMA / radio and returns the
   peripheral to a known-idle state.  After the abort, the scene transitions to
   its pre-operation state.  Any subsequent completion event (raced past the
   abort) must be a no-op when scene state is no longer "operation in progress".

#### When blocking is acceptable

A blocking pattern is acceptable when **all** of the following are true:

- The operation completes in **bounded, short** wall time (typically <50 ms) —
  short enough that no animation frame is visibly skipped.
- The operation does not depend on an external event that could fail to arrive
  (e.g. waiting for an ESP32 SPI response with no built-in timeout is **not**
  short and bounded — wrap it).
- Re-architecting as async would require duplicating substantial state across
  multiple `on_event` invocations with no concrete UX benefit (no animation
  needed, no cancel button, no concurrent work to do).

When you choose a blocking pattern despite this rule, document the choice with a
comment near the blocking call site explaining which of the above conditions
holds.

#### Forbidden patterns

- **Never `vTaskDelay()` inside a scene `on_event` handler.**  Use a redraw tick
  or a software timer if you need a delayed action; use a state-machine
  transition if you need to "wait" for a hardware event.
- **Never spin-wait on a flag set by an ISR** (e.g. `while (!subghz_tx_tc_flag);`).
  The ISR should post a queue event; the consumer should receive it.
- **Never call `HAL_Delay()` from a scene handler.**  `HAL_Delay()` blocks the
  whole task and breaks the watchdog discipline.
- **Never receive on the main queue from inside a blocking delegate** unless that
  delegate has fully replaced the scene's event loop — partial replacement
  starves the scene of events when the delegate returns control.
- **Never allocate memory in an ISR** or call any FreeRTOS function whose name
  does not end in `FromISR`.

#### Current async-ready infrastructure

These pieces are already in place and should be used by any new async work:

| Infrastructure | Where | What it does |
|----------------|-------|--------------|
| `main_q_hdl` | `m1_tasks.h`, `m1_main_task.c` | Main task event queue (`S_M1_Main_Q_t`) |
| `Q_EVENT_SUBGHZ_TX` | `m1_tasks.h`, `m1_int_hdl.c` | Posted by TIM1 UP ISR after DMA TC + final pulses |
| `Q_EVENT_SUBGHZ_RX` | `m1_tasks.h`, `m1_int_hdl.c` | Posted by TIM1 CC ISR per captured edge |
| `Q_EVENT_KEYPAD` | `m1_tasks.h`, button driver | Posted by the keypad driver on button transitions |
| `Q_EVENT_NFC_*`   | `m1_tasks.h`, `nfc_driver.c` | NFC worker state-machine event family |
| `Q_EVENT_IRRED_TX` | `m1_tasks.h`, IR driver | Posted on IR transmission completion |
| Scene draw tick | `m1_subghz_scene.c`, `m1_scene.c` | Periodic `draw()` invocation while waiting on `xQueueReceive` |
| `app->need_redraw` | `SubGhzApp` and generic scene context | Coalesced redraw flag — set in handlers, cleared by the scene loop |

The DMA-TC → ISR → queue plumbing for Sub-GHz TX **exists end-to-end**, and
the Read Raw scene consumes `Q_EVENT_SUBGHZ_TX` directly in its `on_event`
handler (implemented in PR #470), enabling live sine-wave animation and
hold-to-repeat TX.

#### Async TX state machine

The Read Raw scene uses a fully async, non-blocking TX architecture with four
explicit Momentum-aligned states defined in `m1_subghz_read_raw_state.h`:

- `SubGhzReadRawStateTX` — one-shot TX from a freshly-recorded capture (Idle → TX → Idle).
- `SubGhzReadRawStateTXRepeat` — hold-to-repeat from Idle (TX → TXRepeat while OK held).
- `SubGhzReadRawStateLoadKeyTX` — one-shot TX from a pre-loaded file (Loaded → LoadKeyTX → Loaded).
- `SubGhzReadRawStateLoadKeyTXRepeat` — hold-to-repeat from Loaded.

The async TX API (declared in `m1_sub_ghz.h`):

- `sub_ghz_replay_prepare_datafile(path, freq, mod)` — populate streaming globals for a
  native `.sgh` file; no conversion, no temp file.
- `sub_ghz_replay_prepare_flipper(sub_path, &out_tmp_path)` — convert a Flipper/PACKET
  source to a temp `.sgh` at `/SUBGHZ/_flipper_tmp.sgh`; returns the path via
  `out_tmp_path` so the scene can track and unlink it.
- `sub_ghz_replay_start_async()` — arm TIM1+DMA and return immediately;
  `Q_EVENT_SUBGHZ_TX` events drive subsequent steps from the scene's `on_event`.
- `sub_ghz_replay_continue_async(repeat_on_idle)` — called from the scene's
  `SubGhzEventTxComplete` handler; returns `SUBGHZ_REPLAY_ASYNC_RUNNING` (more bursts
  to come), `SUBGHZ_REPLAY_ASYNC_DONE`, or `SUBGHZ_REPLAY_ASYNC_ERROR`.
- `sub_ghz_replay_abort()` — synchronous teardown for BACK / scene exit; safe to call
  even after natural completion.

**Blocking wrappers retained for legacy replay callers:**
`sub_ghz_replay_flipper_file()` and `sub_ghz_replay_datafile()` remain for the
Saved scene's PACKET/key emulate path, Playlist transmissions, Remote button TX,
Bind Wizard TX steps, Add Manually TX, and Flipper integration replay. These
callers do not need cancel-mid-TX or animation; the blocking wrappers run a private
mini event loop internally and are implemented in terms of the async primitives.  The temp file
`/SUBGHZ/_flipper_tmp.sgh` lifetime is managed internally by these wrappers.  For the
Read Raw scene, the temp file (when produced by `sub_ghz_replay_prepare_flipper()`) is
tracked via a scene-local `tx_unlink_path` buffer and unlinked on TX completion, abort,
or scene exit.

**TIM1 sharing discipline:** Read Raw must call `sub_ghz_rx_deinit_ext()` before
`sub_ghz_replay_start_async()` so the TX arming path cannot race the prior RX
input-capture configuration.  `sub_ghz_replay_start_async()` assumes this gate is
already done by the caller.  When Read Raw stays in-scene after TX completes
(`continue_async()` returns DONE/ERROR) or after a BACK abort, it restores listening
mode via `start_passive_rx()`.  On `scene_on_exit()`, it aborts and then performs
full radio teardown instead of restarting passive RX.

**Hold-to-repeat:** On `Q_EVENT_SUBGHZ_TX` completion, the scene peeks the OK button
state via `HAL_GPIO_ReadPin` (no FreeRTOS queue side effects).  If OK is still held, the
state transitions to the repeat variant (TX → TXRepeat, LoadKeyTX → LoadKeyTXRepeat)
and `continue_async(true)` re-arms the next burst.  When OK is released or the
one-shot completes without a held press, `continue_async(false)` drives the final
teardown and the scene returns to Idle or Loaded.

---

### SI4463 Radio State Management — `menu_sub_ghz_init()` / `menu_sub_ghz_exit()`

> **Every caller of a function that powers off the SI4463 MUST restore radio state
> before using the radio again.**  This is the single most common source of
> "radio works in tool X but not in tool Y" bugs.

**Background.** `menu_sub_ghz_exit()` deasserts the SI4463 ENA pin, completely
powering off the radio.  After this, the chip is unresponsive — SPI commands
return garbage, RX captures zero edges, TX produces no output.
`menu_sub_ghz_init()` calls `radio_init_rx_tx()` with a full PowerUp + patch
load + config reset, restoring the radio to a known good state.

**The pattern:**

1. **Blocking delegates** (Spectrum Analyzer, Freq Scanner, RSSI Meter,
   Weather Station, Brute Force, Add Manually, Frequency Reader) each call
   `menu_sub_ghz_init()` at their top and `menu_sub_ghz_exit()` at their
   bottom.  They own their own radio lifecycle — this is correct.

2. **`sub_ghz_replay_flipper_file()`** and **`sub_ghz_replay_datafile()`** both
   call `menu_sub_ghz_exit()` before returning.  **Any caller that performs
   additional direct radio operations after the wrapper returns must call
   `menu_sub_ghz_init()` first.**  Current wrapper users include:
   - `m1_subghz_scene_saved.c` — PACKET/key emulate handler (immediate re-init)
   - `m1_subghz_scene_playlist.c` — `playlist_transmit_next()` (immediate re-init)
   - `m1_subghz_scene_remote.c` — remote button TX helper (immediate re-init)
   - `m1_subghz_scene_bind_wizard.c` — bind-step TX helper (immediate re-init)
   - `m1_sub_ghz.c` — Add Manually replay path
   - `m1_flipper_integration.c` — Flipper `.sub` replay integration

   The Read Raw scene no longer calls these blocking wrappers for TX — it uses
   the async API (`sub_ghz_replay_prepare_*/start_async`) and restores radio
   state via `start_passive_rx()` after TX completion or abort.

3. **Scene-native RX starters** (`start_rx()` in Read, `start_raw_rx()` in
   Read Raw) call `menu_sub_ghz_init()` before configuring RX, so they
   recover from any prior powered-off state regardless of which scene
   the user was in before.
4. **Read hopping** applies its first frequency before starting RX and dwells
   for `SUBGHZ_HOPPER_DWELL_MS` (750 ms). Normal hops retain the lightweight
   synthesizer-only retune; Smart ID-guided hops use
   `subghz_retune_custom_config_ext()` to reconfigure OOK/FSK and re-arm TIM1.
   Guided retunes discard the queue-length-at-entry set of stale RX events in a
   critical section and requeue every non-RX event, so old-channel pulses cannot
   decode under the new channel and keypad/TX/control events survive.
   Never restore the old behavior that skipped hopper entry zero or forced a
   preset's default modulation regardless of `subghz_scan_config.modulation`.
5. **FSK-family direct RX requires decode-mode edge filtering.** GPIO0 uses
   `0x14` (RX_DATA), matching Silicon Labs' Direct RX example, while
   `SI446x_Set_Modem_Profile()` streams the selected WDS-generated modem,
   BCR/decimation, channel-filter, AGC, raw-data, and synthesizer blocks. FM238
   additionally uses direct asynchronous data sourcing (`0x0A`).
   `TIM1_CC_IRQHandler` uses profile/rate-aware filtering
   (`subghz_rx_edge_accept_profile()`): 5 µs for MSK100K and 50 µs for
   GFSK10K raw capture, while slower FSK retains the 20/80 µs limits. Without
   filtering, raw noise can flood the main queue and cause a watchdog boot
   loop. The active operation's `profile_idx`, not the Read UI preset, drives
   this selection and named-band retuning. CUSTOM conversion uses the FSK base
   for all three FSK-family modulations (FSK/GFSK/MSK), preserves the selected
   named band's base frequency, and never indexes `subghz_band_steps` with
   `SUB_GHZ_BAND_EOL` during replay completion or abort.

**Rules for new code:**
- If you call `sub_ghz_replay_flipper_file()` or `sub_ghz_replay_datafile()`, call
  `menu_sub_ghz_init()` before any subsequent direct radio operation outside the wrapper.
- If you write a new blocking delegate, call `menu_sub_ghz_init()` at the
  top and `menu_sub_ghz_exit()` at the bottom.
- If you write a new RX scene, call `menu_sub_ghz_init()` before starting
  RX — never assume the radio is already powered on.
- **Never assume radio state is preserved across scene transitions** — a
  blocking delegate may have run and powered off the radio between the
  user's last scene and yours.

### Pager FLEX4 synchronous RX lifecycle

- Pager Config uses `subghz_pager_rx_configure_ext()` to load a pager-only WDS
  profile and retune the active channel after `menu_sub_ghz_init()`. Do not put
  pager-only or FLEX4 indices into the general `subghz_modem_profiles` array;
  ordinary Read and Raw paths accept only binary edge input.
- POCSAG, FM95, and FLEX2 use normal TIM1 input capture. FLEX4 instead routes
  GPIO0=`RX_DATA` and GPIO1=`RX_DATA_CLK`, then starts EXTI sampling without
  starting TIM1. The ISR only calls the allocation-free bit packer; it never
  allocates, logs, posts per-symbol events, or decodes.
- The 256-byte sample ring lives in the heap-owned pager state. The scene drains
  it every 10 ms, and a dropped complete byte resets FLEX framing and sets the
  overrun indication rather than allowing dibit misalignment.
- Sampler startup configures GPIO0 as a digital input before enabling GPIO1's
  rising-edge clock interrupt. Every stop path calls
  `subghz_flex_sampler_stop_ext()` before radio teardown. It clears the buffer
  pointer, returns GPIO1 to plain input, restores PB8's pull-up/falling-edge
  charger mapping, clears both pending EXTI flags, and only then re-enables
  EXTI8. A Pager Config transition stops the old mode before applying the new
  one; final scene exit also flushes partial FLEX fragments and restores the
  saved generic Sub-GHz frequency/modulation settings.

### Pager TX lifecycle

- The pager action menu owns Receive / Send / Pager Config. It snapshots the
  general Sub-GHz settings once per action session, including the send-first
  path; receiver/config/TX share that snapshot and only final session exit
  restores it. Entering actions stops RX; entering the receiver starts it on
  the pager state's selected channel. TX always begins with an explicit
  review/confirmation and stops the active receiver before writing the native
  waveform or configuring radio state.
- `sub_ghz_replay_set_modem_profile_once_ext()` applies the PAGER-TX WDS
  profile to exactly the next TX opmode and then clears itself. Do not leave a
  persistent override that could alter unrelated replay. This path is only for
  POCSAG/FLEX2; never route FLEX4 through the binary serializer.
- FLEX4 uses `subghz_flex4_tx_start_ext()` for the 1600-baud header and selected
  4FSK body in two phases. The Si4463 supplies `TX_DATA_CLK` on GPIO1; the MCU
  advances GPIO2's serial bit on each falling clock edge. Start initializes the
  first bit before `Radio_Start_Tx`, and completion is posted only after the
  final bit's sampling edge. Do not generate this clock from TIM1 or update data
  in an SPI-dependent ISR.
- Successful completion, BACK cancellation, start failure, and scene exit share
  the existing async replay cleanup for binary TX or
  `subghz_flex4_tx_abort_ext()` for FLEX4. Remove `/SUBGHZ/_pager_tx.sgh` on
  every binary path. Both abort paths restore the selected RX profile and the
  shared GPIO1/charger mapping; returning to the action menu or exiting the app
  stops it again. Regional transmit checks and the ISM-block result path remain
  intact.
- The recursive `subghz-menu-audit` covers action/receiver/config entry and
  compose/review/cancel without RF. Actual POCSAG/FLEX2 transmission is only in
  the opt-in `tx-menu-audit` path and requires an authorized test channel.
  `subghz-flex4-tx-rx` separately validates authorized RF completion and an
  on-target digital decode loopback; the time-division-duplex radio cannot
  receive its own RF, so neither proves independent off-air decoding.

### ESP32 Coprocessor State Management — `m1_esp32_init()` / `m1_esp32_deinit()`

> **Every blocking delegate that uses the ESP32 MUST call `m1_esp32_deinit()`
> on ALL exit paths — including early returns, error paths, and normal
> completion.**  Failing to deinit leaves the SPI transport and GPIO
> interrupts active, wasting power and potentially interfering with
> subsequent ESP32 operations from other modules.

**Background.** The ESP32-C6 coprocessor communicates with the STM32 via SPI.
Two initialization layers exist, but they are not both required by every
firmware variant:

1. `m1_esp32_init()` — HAL-level SPI peripheral + GPIO + interrupt setup
   (in `m1_esp32_hal.c`). Sets `esp32_init_done = TRUE` and is required by all
   transports.
2. `esp32_main_init()` — Creates the legacy AT `spi_trans_control_task` and
   resets the coprocessor. This is required only for
   `ESP32_TRANSPORT_AT`. Native RPC and SiN360 must not pay this reset/task
   startup cost.

`m1_esp32_deinit()` tears down the SPI peripheral and interrupts. When the
legacy AT task exists, it is signalled, joined with a bounded wait, and its
RTOS objects are released. The next AT session recreates it on demand.
Background owners for persistent WiFi station, hotspot, and Bluetooth Direct
sessions can keep the transport alive across an otherwise routine deinit.

**The pattern for ESP32-using blocking delegates:**

```c
void my_esp32_operation(void)
{
    m1_esp32_rpc_foreground_acquire();
    m1_esp32_ensure_init();
    esp32_transport_t transport = m1_esp32_active_transport();
    if (m1_esp32_lifecycle_at_task_required(transport) &&
        !get_esp32_main_init_status())
        esp32_main_init();

    /* ... do work ... */

    m1_esp32_deinit();
    m1_esp32_rpc_foreground_release();
}
```

**Rules for new code:**
- Match that cleanup order on every return path: acquire before init, deinit,
  then release foreground ownership. Do not release ownership before SPI
  teardown, because the background relay can immediately race the deinit.
- `m1_esp32_deinit()` is safe to call even if init was not fully successful
  (it checks `esp32_init_done` internally). Keep cleanup in one exit path;
  do not deinit once in an error branch and again in the scene's `on_exit`.
- **Never leave the ESP32 SPI transport initialized after a blocking
  delegate returns** unless a documented persistent background owner holds it.
- **Native RPC does not use the AT task.** The native PING/GET_STATUS probe
  runs over full-duplex M1 Link without `esp32_main_init()`. Only the AT
  fallback in `m1_esp32_caps_init()` starts the legacy task for AT detection.
  Starting it unconditionally resets native firmware and can also contend
  with its full-duplex traffic.
- **BLE stop paths must be safe before NimBLE starts.** The brain initializes
  NimBLE lazily, and its function table is NULL beforehand. Never call GAP/host
  APIs directly without checking host initialization; use `ble_extadv_stop()`,
  which no-ops until `ble_host_ensure_started()` has succeeded. This includes
  background Bluetooth Direct disable synchronization, not just active scenes.
  Validate a disabled-Direct boot and a subsequent WiFi request on real hardware.
- **Every ESP32-backed WiFi or Bluetooth scene pauses the qMonstatek/brain
  relay.** The reference-counted `m1_esp32_rpc_foreground_acquire()/release()`
  lease suppresses relay polling across the complete foreground operation,
  preventing repeated background RPC calls from starving lifecycle mutexes. It
  is not a transaction lock: each feature RPC still uses the normal bounded
  per-call transaction mutex. This applies to all delegate macros and to custom
  scenes, including Scan & Connect, Target actions, General/Net/Sniff/Attack
  tools, ESP-NOW Peer Link, Signal Finder, and AirTag Monitor.
- **Active asynchronous scenes hold the lease until `on_exit`.** A blocking
  delegate releases after its function returns; a scene that remains active
  and polls the coprocessor releases only after scene cleanup and SPI deinit.
- **Do not start `esp32_main_init()` merely to read a capability bitmap.**
  Select it with `m1_esp32_lifecycle_at_task_required(transport)` so only
  `ESP32_TRANSPORT_AT` receives the legacy reset/task path. Other transports
  retain their existing behavior.
- **STM32/ESP32 OTA downloaders share `fw_download_ui_begin()` / `fw_download_ui_finish()`.** These helpers preserve acquire → init → deinit → release order on every return path. Essential stored-ZIP installation runs while foreground ownership is held and services the watchdog during reads/writes.\r\n- **Keep the scene-wide test in sync.** `tests/test_esp32_scene_lifecycle.c`
  checks all WiFi/Bluetooth delegate macros and custom lifecycle paths for the
  correct order. Add new delegate files and custom scenes to that test rather
  than introducing an unleased one-off implementation.

Modules following the transport-specific lifecycle include every WiFi blocking
delegate, native Recon WPS/channel/deauth/CSI, Target actions, ESP-NOW Peer
Link, and Bluetooth Signal Finder/AirTag Monitor. The generic `m1_scene_pop()`
error path invokes the scene's `on_exit`, which is the single cleanup owner for
active scenes. Target menu exit also deinitializes unconditionally so a selected
network cannot leave a hidden transport behind.

### NFC Worker State Management — `Q_EVENT_NFC_*` Events

> **The NFC worker task's state machine must handle ALL stop events sent
> to it.**  An unhandled event leaves the worker in `NFC_STATE_PROCESS`
> indefinitely, preventing `nfc_deinit_func()` from running and leaving
> `EN_EXT_5V` asserted.

**Background.** The NFC worker runs in a dedicated RTOS task
(`nfc_worker_task` in `nfc_driver.c`) with a 4-state machine:
`WAIT → INITIALIZE → PROCESS → DONE → WAIT`.  Transitions from PROCESS
to DONE are driven by events sent to `nfc_worker_q_hdl`.

**Handled stop events (trigger transition to `NFC_STATE_DONE`):**
- `Q_EVENT_NFC_READ_COMPLETE` — read operation finished
- `Q_EVENT_NFC_EMULATE_STOP` — emulation cancelled by user
- `Q_EVENT_NFC_STOP` — generic stop (cancel any operation in progress)

**The `NFC_STATE_DONE` handler calls `nfc_deinit_func()` and deasserts
`EN_EXT_5V`, so it is critical that every stop path reaches it.**

**Rules for new code:**
- If you add a new NFC stop event type, add a handler for it in the
  `NFC_STATE_PROCESS` case of `nfc_worker_task`.
- Always send a stop event to the worker before exiting an NFC blocking
  delegate — never rely on `menu_nfc_deinit()`'s `vTaskDelete()` to clean
  up, as that skips `nfc_deinit_func()`.
- `menu_nfc_deinit()` must call `nfc_worker_shutdown()`. Shutdown queues
  `Q_EVENT_NFC_STOP`, waits up to 250 ms for normal DONE/WAIT cleanup, and only
  uses forced role deinit after deleting a worker that failed to become idle.
- Only real card detection sends `Q_EVENT_NFC_READ_COMPLETE` to `main_q_hdl`.
  `NFC_Polling_DeInit()` performs RF cleanup without posting a UI completion.
- Role selection does not initialize hardware. `NFC_SwitchRole()` only cleans up
  and selects function pointers; `NFC_STATE_INITIALIZE` calls the selected init
  function exactly once.

### IR Hardware State Management — `infrared_encode_sys_init()` / `_deinit()`

> **Every call to `infrared_encode_sys_init()` MUST be followed by
> `infrared_encode_sys_deinit()` — even if the TX complete event is not
> received.**  Skipping deinit on timeout leaves timer/DMA resources
> allocated, and the next `init()` call may fail or behave unpredictably.

**Background.** `transmit_command()` and `transmit_raw_command()` call
`infrared_encode_sys_init()` internally but do NOT call deinit — the
caller is responsible for deiniting after the `Q_EVENT_IRRED_TX` event.

**The pattern for IR TX loops (Send All, single-shot, raw):**
```c
transmit_command(&cmd);
/* Wait specifically for Q_EVENT_IRRED_TX, ignoring unrelated events.
 * BACK cancels.  Always deinit regardless of outcome. */
S_M1_Main_Q_t tx_q;
uint32_t deadline = HAL_GetTick() + 3000;
bool tx_done = false;
while (!tx_done) {
    uint32_t remaining = (HAL_GetTick() < deadline) ? (deadline - HAL_GetTick()) : 0;
    if (remaining == 0) break;
    if (xQueueReceive(main_q_hdl, &tx_q, pdMS_TO_TICKS(remaining)) != pdTRUE) break;
    if (tx_q.q_evt_type == Q_EVENT_IRRED_TX)
        tx_done = true;
    else if (tx_q.q_evt_type == Q_EVENT_KEYPAD)
        xQueueReceive(button_events_q_hdl, &bs, 0); /* drain to keep in sync */
}
infrared_encode_sys_deinit();  /* ← ALWAYS, even on timeout */
```

**Rules for new code:**
- Never skip `infrared_encode_sys_deinit()` — it must be called on every
  path after `transmit_command()` / `transmit_raw_command()`, regardless
  of whether `Q_EVENT_IRRED_TX` was received.
- When waiting for `Q_EVENT_IRRED_TX`, loop and ignore unrelated events
  (especially `Q_EVENT_KEYPAD`) — a single `xQueueReceive` may dequeue a
  keypad event instead.  Always drain `button_events_q_hdl` when consuming
  a keypad event to keep the two queues in sync.
- The event-loop single-shot TX handler already follows this pattern
  (deinit in the `Q_EVENT_IRRED_TX` handler).  The Send All loop must
  do the same for each iteration.
- CLI parsed TX (`ir tx`), legacy `mtest 40`, and Custom Remote use the blocking
  `infrared_send_parsed_signal()` / `infrared_send_raw_signal()` wrappers in
  `m1_infrared.c`. Quick Remote and Universal Remote single-signal UI use nonblocking
  `infrared_parsed_start()` / `infrared_raw_start()` and retain their existing
  completion-event cleanup. Universal Send All and CLI brand TX use the shared
  `infrared_wait_tx_completion()` wrapper after each start, then wait 200 ms before
  starting the next signal. All RAW callers share `s_ir_raw_ota_buffer`.
  The blocking wrappers use a three-second deadline;
  parsed post-processing releases the OTA buffer after normal completion, while
  cancellation, timeout, or failed startup calls
  `m1_ir_ota_frame_post_process(0xFF)`. Never manually free the OTA pointer.
  `ir-cli-rx` covers bounded decoded CLI reception, rejection, and cleanup;
  `ir-cli-tx` exercises parsed, short RAW, and 512-sample RAW CLI TX, legacy TX,
  and subsequent RPC responsiveness;
  Saved and Custom Remote hold OK to repeat parsed/RAW signals until release through `infrared_tx_ok_held()`, which combines physical GPIO and RPC press/release state; USB session cleanup clears the injected state. `ir-raw-tx` covers click and held saved-RAW transmission, release, and cleanup; `ir-custom-move` covers custom Send release after its file-order check.

### Read Raw Scene State Management — TIM1 ISR / `start_passive_rx()` / `start_raw_rx()`

> **TIM1 input-capture MUST NOT be started during passive listen mode.**
> Starting it while `subghz_record_mode_flag == 0` causes the ISR to enqueue
> a `Q_EVENT_SUBGHZ_RX` for every noise edge (thousands per second at 433 MHz),
> flooding the main queue and preventing the 200 ms timeout that drives RSSI
> refreshes and the sine-wave animation.

**Background.** The Read Raw scene uses two radio states:

- **Passive listen** (Start / Idle) — SI4463 in RX for live RSSI; TIM1 ISR is
  NOT started.  The 200 ms queue timeout fires reliably and drives animations /
  RSSI updates.
- **Recording** — TIM1 ISR armed so captured edges flow into the ring buffer.

**The canonical timer lifecycle:**
```
scene_on_enter
  └─ start_passive_rx()          ← sub_ghz_rx_init_ext() only, NO rx_start
OK pressed (Start → Recording)
  └─ start_raw_rx()              ← sub_ghz_rx_start_ext() THEN record_mode_flag = 1
OK / BACK pressed (Recording → Idle)
  └─ stop_raw_rx()               ← sub_ghz_rx_pause_ext() + flush; NO rx_start at end
scene_on_exit
  └─ (recording) stop_raw_rx()   ← same cleanup including LED blink-off
  └─ (always)   sub_ghz_rx_deinit_ext() + opmode ISOLATED
```

**Rules for new code in or around the Read Raw scene:**

- `subghz_scene_app_run()` must zero the shared heap path storage before
  assigning `raw_load_path`, `raw_filepath`, `tx_path`, and `saved_filepath`.
  Uninitialized path bytes make a fresh scene enter Loaded/Send mode with a
  garbage filename instead of Start/REC mode.
1. **Never call `sub_ghz_rx_start_ext()` inside `start_passive_rx()`.**  The
   timer must only be started when recording actually begins.
2. **In `start_raw_rx()`, set `subghz_decenc_ctl.pulse_det_stat = PULSE_DET_ACTIVE`
   and call `sub_ghz_rx_start_ext()` *before* setting `subghz_record_mode_flag = 1`.**
   This ensures the ISR state machine is initialised before any edge is captured.
3. **`stop_raw_rx()` pauses the timer but must NOT restart it.**  Passive Idle
   mode does not need TIM1 running.
4. **Never call `sub_ghz_rx_pause_ext()` in `scene_on_exit()` for Start/Idle.**
   The timer was never started in those states; calling pause on a stopped timer
   can trigger `Error_Handler()` via `HAL_TIM_IC_Stop_IT()`.  Call
   `sub_ghz_rx_deinit_ext()` directly — it checks `timerhdl_subghz_rx.State`
   before de-initialising and is safe regardless of run state.
5. **Use `stop_raw_rx()` on ALL exit paths when recording is active** (including
   scene exit), not inline teardown code.  `stop_raw_rx()` turns off the LED
   fast-blink — inline code that omits `m1_led_fast_blink(... OFF)` leaves the
   RGB LED blinking after leaving the scene.
6. **Displayed sample count must follow actual capture accounting, not RSSI.**
   `m1_ringbuffer_peek()` leaves each chunk queued while `m1_sdm_fill_buffer()`
   is retried at most three times. Only an accepted enqueue advances the ring;
   a persistent failure propagates out of `sub_ghz_rx_raw_save()` and stops the
   final drain. Full 512-duration flushes and accepted partial flushes increment
   `subghz_record_total_samples`; rejected chunks are never counted. Stop first
   drains all full chunks and then every partial chunk. The waveform cursor advances for captured edges as well as for RSSI above
   threshold; neither the count nor capture activity may be suppressed when
   valid edges arrive below the configured RSSI threshold. Do not gate TIM1
   capture on the scene's RSSI reading; valid FSK edges can be present even
   when the metered RSSI path does not reflect them.
7. **When staying in the Read Raw scene after TX completion or BACK abort, restore
   radio via `start_passive_rx(app)`** (not an inline restart block).  The scene calls
   `start_passive_rx(app)` from its `SubGhzEventTxComplete` handler (when
   `sub_ghz_replay_continue_async()` returns DONE/ERROR) and from its BACK handler
   (after `sub_ghz_replay_abort()`).  On `scene_on_exit()`, the scene aborts and then
   performs full teardown (`sub_ghz_rx_deinit_ext()` + isolated opmode), so it must
   **not** restart passive RX there. `sub_ghz_replay_prepare_flipper()` can mutate
   `subghz_custom_freq_hz`, `subghz_replay_band`, and `subghz_scan_config.modulation`;
   `start_passive_rx()` re-applies `app->freq_idx/mod_idx` via `subghz_apply_config_ext()`
   to restore the user-selected config.  An inline restart that reuses mutated replay
   globals can resume on the wrong frequency/modulation context after replay.

### Home Screen Backlight — Do Not Wake on Background Refresh

> **Never call `startup_info_screen_display()` or `m1_gui_welcome_scr()` from a
> background update path (battery, clock, SD card, or any periodic event).
> Both functions turn the backlight on and reset the inactivity timer, which
> wakes the screen without user interaction and prevents the saver timeout from
> ever expiring.**

**Background.** `startup_info_screen_display()` has two hardware side effects at the
end of every call:
1. `lp5814_backlight_on(M1_BACKLIGHT_BRIGHTNESS)` — turns the backlight on regardless
   of the current saver state.
2. `m1_device_stat.active_timestamp = HAL_GetTick()` — resets the inactivity timer,
   effectively restarting the full backlight timeout.

Both side effects are intentional for the call sites that **wake** the device (power-up
sequence, firmware update messages, user presses BACK from the main menu).  They are
**wrong** for background refresh paths.

**The two functions and when to use each:**

| Function | Use for | Backlight | Timer |
|----------|---------|-----------|-------|
| `startup_info_screen_display(msg)` | Power-up, FW update messages, user-initiated navigation to home | ON | Reset |
| `startup_home_screen_refresh()` | Background redraw — battery level/state changed, clock minute advanced | ✗ unchanged | ✗ unchanged |

**Rules for new code that redraws the home screen:**

1. **If the redraw is triggered by user input** (pressing BACK from the menu, completing
   a module and returning to home), use `startup_info_screen_display("")` or the
   `m1_gui_welcome_scr()` wrapper — these legitimately wake the display.
2. **If the redraw is triggered by a background event** (`Q_EVENT_BATTERY_UPDATED`,
   a clock tick, an SD-card state change, or any other periodic event), use
   `startup_home_screen_refresh()` only.  Do NOT call `m1_gui_welcome_scr()` or
   `startup_info_screen_display()`.
3. **Never reset `m1_device_stat.active_timestamp` in a background redraw.**  The
   inactivity timer must only advance from actual user keypresses (set in
   `system_periodic_task()` when `event_change & BUTTON_EVENT_ACTIVE` fires).
4. **The `Q_EVENT_BATTERY_UPDATED` handler in `m1_menu.c`** is the canonical
   example of the correct pattern — it calls `startup_home_screen_refresh()`.
   Any new event type that causes a home screen redraw must follow the same pattern.
5. **`lcd_saver_update()` in `m1_system.c`** controls the backlight based solely on
   `HAL_GetTick() - m1_device_stat.active_timestamp`.  Any code path that sets
   `active_timestamp` outside of a button-press event will extend the backlight
   timeout by the full configured period, defeating the saver.

**Implementation note — `s_home_scr_text` — preserving status text across background redraws:**
`startup_home_screen_refresh()` must redraw with the *same* text that was last passed to
`startup_info_screen_display()`, not an empty string.  Passing `""` would silently erase
user-visible messages such as "UPDATE COMPLETED!" or "ROLLBACK COMPLETED!" whenever the
battery/clock refresh fires in the background.  The implementation uses a 32-byte static
buffer `s_home_scr_text` in `m1_system.c`:
- `startup_info_screen_display(msg)` copies `msg` into `s_home_scr_text` (null-guarded
  `strncpy`) before drawing.
- `startup_home_screen_refresh()` calls `home_screen_draw_content(s_home_scr_text)`,
  replaying whatever text was last set by the wake path.
- On a fresh boot `s_home_scr_text` is zero-initialised (BSS), so the refresh draws an
  empty status line — correct for the normal idle screen.
- The buffer is **only** written by `startup_info_screen_display()`; the refresh path
  is read-only with respect to the buffer.

**Implementation note — `old_stat` ownership in `battery_indicator_update()`:**
The `old_stat` static variable in `battery_indicator_update()` is shared between the
1 s battery-refresh timer block and the 25 ms LED indicator state machine that runs
immediately after in the same function.  **Do not update `old_stat` inside the 1 s
timer block.**  If you do, the LED state machine sees no change on the same tick and
skips the LED transition when charging state changes on a timer boundary.  Only
`old_level` and `old_minute` are updated in the timer block; `old_stat` is exclusively
maintained by the LED section at the bottom of `battery_indicator_update()`.

---


### LF-RFID RAW file streaming

- `lfrfid_raw_emulate_load()` validates the complete file, retains the open `FIL`
  and bounded chunk allocation, and splits the existing 7,200-entry waveform
  allocation into two 3,600-pulse banks. Retained chunks resume by pair offset.
- `rfid_emul_handler()` calls `lfrfid_raw_emulate_advance()` at bank wrap. RAW bank
  switches notify `Q_EVENT_UI_LFRFID_RAW_REFILL` with `xQueueSendFromISR`; FatFS
  reads and rewinds run only in `lfrfidThread`, never in TIM5 ISR context.
- `Q_EVENT_UI_LFRFID_EMULATE_STOP` and `lfrfid_DeInit()` both call
  `lfrfid_raw_emulate_stop()` to close the file, free the chunk, and restore the
  original waveform base. Queued refill events become no-ops once inactive.
- RAW Info/Delete use the validated full-file 32-bit count, not the active bank
  length. `rfid-raw-emulation` exercises 7,201 pulses, refill, stop, and re-entry
  without claiming independent off-air decoding.
