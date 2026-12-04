# Code review: relay prototype (2026-12-03)

The file:line references point at the code **before** the fixes (commit `2410d3f` plus the uncommitted makefile change). Every item below is marked *applied* or *not applied*.

## Critical: undefined behaviour and wrong protection results

### C1. Use-after-free race between worker exit and enqueue (applied)
- **Where:** `threads/source/worker_thread.c:40,136,140`, `threads/source/pcap_thread.c:45,61-64`
- **Problem:** Workers were detached. On the idle timeout a worker called `queue_destroy` itself and then set `status = DEAD`, a plain `enum` written from one thread and read from another, which is a data race. The pcap thread checked `status` and *then* called `enqueue`. If the worker timed out in between, `enqueue` locked a destroyed mutex and wrote into a freed buffer. `manage_id` also `free`d a worker whose thread could still be running.
- **Fix:** The pcap thread now owns every worker, and workers free nothing.
  - The queue has a `closed` flag. `dequeue` sets it *under the queue lock* when it times out, and from then on `enqueue` returns `false`. A packet can never be handed to a worker that has decided to quit.
  - Workers are joinable. `status` is an `atomic_int`, stored with release order as the worker's last action.
  - `destroy_worker` does close → `pthread_join` → `queue_destroy` → `free`.
  - When `enqueue` refuses, `dispatch` reaps the worker and respawns it once.
  - `reap_dead_workers` runs every second.
- **Verified:** `make tsan` with `-DWORKER_IDLE_TIMEOUT_SEC=1`, with 20 MCUs sending every 0.9–1.1 s: 80 exit/respawn cycles and 0 ThreadSanitizer reports. `make asan` (ASan, UBSan and LeakSanitizer): 123 respawns and 0 errors.

### C2. The 51 time-overcurrent state was lost every 3 s of silence (applied)
- **Where:** `threads/include/worker_thread.h:11`
- **Problem:** `DEFAULT_TIMEOUT 3` ended a worker, and with it the `state_function` accumulator, after 3 s without packets. `DT_LIM 120` shows that sample gaps of up to 120 s are meant to be integrated. An MCU reporting less often than every 3 s therefore restarted from an empty accumulator on every sample and could never trip 51.
- **Fix:** `WORKER_IDLE_TIMEOUT_SEC = DT_LIM·TIMESTAMP_TO_SEC + 30` (150 s). It can be overridden with `-D` for testing. A worker now exits only after a gap that the 51 function would skip anyway.
- **Not applied, your call:** when `dt > DT_LIM`, `evaluate_overcurrent_protection` skips the sample but *keeps* the accumulator, whereas a worker restart resets it. Pick one behaviour: resetting `acc` on a long gap would make the two consistent.

### C3. The worker limit also blocked existing MCUs (applied)
- **Where:** `threads/source/pcap_thread.c:39`
- **Problem:** `manage_id` returned `false` as soon as the map held 128 entries, before it looked up the id. With 128 ids known, every packet was refused, including packets for MCUs that already had a worker. DEAD entries also counted toward the limit.
- **Fix:** Look up the worker first. The limit is checked only when spawning, after reaping dead workers.

### C4. Packets with missing fields were accepted (applied)
- **Where:** `utils/source/packets.c:44-61`
- **Problem:** A missing `id` or `ts` became 0. A missing or non-numeric `current` became `NaN` through `cJSON_GetNumberValue(NULL)`. Every comparison with `NaN` is false, so such a packet **could never trip**, and nothing reported it.
- **Fix:**
  - `id` and `ts` must be numbers that are whole and fit in `int32_t`.
  - `current` must be a finite number.
  - The parse uses `cJSON_ParseWithLength`, and a rejected packet is logged and counted (`parse_err`).

### C5. One error anywhere stopped the whole relay (applied)
- **Where:** `threads/source/worker_thread.c:43,73,129`, `threads/source/pcap_thread.c:21,110`
- **Problem:** `exit()` was called from worker threads on a `socket`/`sendto` failure. `scp(recvfrom(...))` exited on any error, including `EINTR` from a signal. For a protection relay, a transient network error should never stop protection for every MCU.
- **Fix:**
  - A worker logs the error and continues. If its socket can't be opened, it exits on its own and is respawned on the next packet.
  - `recvfrom` errors are logged and the loop continues.
  - Only failing to open or bind the listening socket at start-up is fatal, and even then main exits cleanly with a failure status.

### C6. `pthread_detach` ran before the create was checked, and allocations were unchecked (applied)
- **Where:** `threads/source/worker_thread.c:20,40-44`, `data_structures/source/concurrent_queue.c:10-17`
- **Problem:** A failed `pthread_create` led to detaching an undefined thread id. The `malloc`, mutex and condition-variable initialisations were not checked.
- **Fix:** `init_worker` and `queue_init` check every step, clean up, and return NULL or -1.

### C7. Buffer over-read when sending (applied)
- **Where:** `utils/source/packets.c:21`, `threads/source/worker_thread.c:122-126`
- **Problem:** `serialize_packet` returned `snprintf`'s result, which is the length it *wanted* to write. If the output had been truncated, `sendto(n)` would read past the buffer.
- **Fix:** It returns -1 on truncation, and the worker then skips the send.

### C8. stb_ds implementation compiled into every file (applied)
- **Where:** `makefile:10`
- **Problem:** `-DSTB_DS_IMPLEMENTATION` was passed on the command line, so every `.c` that includes `dynamic_array.h` compiles the implementation. It only linked because a single file included the header. The UI and the worker both need it now.
- **Fix:** The flag is gone, and a new `data_structures/source/stb_ds_impl.c` is the one file that defines it.

### C9. `memset` without `<string.h>`, and parameters filled with NaN (applied)
- **Where:** `utils/source/system_context.c:2,10`
- **Problem:** The file included only `<strings.h>`, so `memset` was implicitly declared. `memset(…, -1, …)` also filled every *byte* of the parameter doubles with `0xFF`, which is NaN.
- **Fix:** Include `<string.h>` and initialise the table with an explicit loop that sets id = -1 and params = defaults.

## Bad practices and smaller bugs

| # | Where (before) | Problem | Status |
|---|---|---|---|
| B1 | `utils/source/functions.c:97` | When a sample's dt was invalid, `tripped51` kept the value from the *previous* sample, and the worker re-sent that old trip. | applied: cleared on that path |
| B2 | `threads/source/worker_thread.c:60,109-110` | The running average gave the new sample 0.9 weight (`alpha` was used the wrong way round), so it barely smoothed. It started from 0. "std" was a mean absolute deviation, and none of it reached `ctx->slots`. | applied: `avg += 0.1·(x−avg)`, seeded with the first sample; the field is renamed `mad_cur`; metrics are published under `slots_lock` |
| B3 | `threads/source/pcap_thread.c:123` | The timeout was passed as `-1` through a `uint32_t` parameter and only turned back into -1 because `init_worker` takes an `int`. | applied: `int`, explicit constant |
| B4 | `data_structures/source/concurrent_queue.c:39,47` | `CLOCK_REALTIME`, so changing the system clock stretches or cuts timeouts. With `err == NULL`, a timeout looped forever. | applied: `CLOCK_MONOTONIC` via a condattr; `err` is optional |
| B5 | `data_structures/source/concurrent_queue.c:28` | A full queue silently overwrote its oldest entry. | applied: still drops the oldest, but counts it (`queue_drops`, shown in the UI) |
| B6 | `utils/source/system_context.c:24` | `get_params` read the table without `params_lock`. | applied |
| B7 | `pcap_thread.h:8,13`, `worker_thread.h:8`, `system_context.h:11`, `functions.h:1,12`, `packets.h:8` | `MAXWORKERS`, `LOG` and the `timestamp`/`current` typedefs were each defined twice. The pcap thread logged as "worker -1". `functions.h` used the guard `PARAMS_H`. `u_char` was redefined. | applied: new `utils/include/common.h` with `LOGW`/`LOGP`, the ports and the types |
| B8 | `threads/source/pcap_thread.c:69-85` | `remove_worker`/`kill_worker` were unused and would have leaked the worker struct. | applied: replaced by `reap_worker`/`destroy_worker` |
| B9 | `makefile:45` | `make run` used `sudo`, but ports 5000/8080 and broadcast don't need root. | applied: removed |
| B10 | `main.c:71-72` | `pthread_create` was unchecked, `printf` had no newline (so the text never appeared), there was no way to shut down, and ~60 lines were commented out. | applied: checked; SIGINT/SIGTERM trigger a clean shutdown; the UI code moved behind `#ifdef SCTR_UI` |
| B11 | `makefile:15,26-29` | The `test` target listed `data_structures/concurrent_queue.c`, which doesn't exist. There was no `clean` target. SDL was always linked. `-Wall` appeared twice. | applied |
| B12 | `text/err.txt` | The run log was tracked by git and rewritten on every run. | applied: in `.gitignore` and removed from the index (the file stays on disk) |
| B13 | `threads/source/worker_thread.c:99-102` | Packets are dropped when their `ts` isn't newer than the last one. A packet reordered by the network is lost. | not applied: needs a decision on how long to wait for late packets |
| B14 | `utils/source/functions.c:82` | The 50 function doesn't latch: a trip clears on the next sample below pickup. Real relays latch a trip until it's reset. | not applied: a protection-design decision |
| B15 | `utils/source/system_context.c` | `predefined_worker_params` is never filled, so every MCU uses `default_params`. | not applied: it belongs to the JSON config work on the todo list |
| B16 | `microui/source/renderer.c` | The window title is `NULL`. | not applied: cosmetic |

## Status interface (`make UI=1`)

`ui/source/ui.c` provides `sctr_ui()`. `main.c` runs the SDL/microui loop on the main thread, as SDL and OpenGL require, and redraws every 100 ms. The UI copies `ctx->slots` under `slots_lock` and draws from that copy, so it never holds the lock while drawing.

```
┌ System ────────────────┐ ┌ Workers ───────────────────────────────────────────┐
│ Uptime        00:00:04 │ │ ID   Avg I  MAD   51 acc       50    51    Last ts │
│ Listen/bcast 5000/8080 │ │ [1]  20.0   0.00  [      0%  ] [ok ] [ok ] 10 (3s) │
│ Workers        3 / 128 │ │ [2]  80.0   0.00  [      0%  ] [TRIP][ok ] 10 (3s) │
│ Packets rx          18 │ │ [5]  30.0   0.00  [█████100% ] [ok ] [TRIP] 111(3s)│
│ Parse errors         3 │ └────────────────────────────────────────────────────┘
│ Old (dropped)        1 │
│ Rejected             0 │   Lamps: green = ok, red = trip, grey = worker idle.
│ Queue overwrites     0 │   51 bar: amber while integrating, red at 100 %.
│ 50 / 51 trips    1 / 1 │
└────────────────────────┘
┌ Details ───────────────┐   Click an ID in Workers to show its parameters
│ MCU 5 (running)        │   (50 pickup; 51 pickup, TMS, k, alpha, k_reset)
│ 51 pickup     10.00 A  │   and the timestamps of its last trips.
│ ...                    │
└────────────────────────┘
```

Ideas for later:
- A log window, reusing `write_log` from `demo/main.c`.
- A per-MCU current sparkline (a small ring buffer in `workerMetrics`).
- Editing parameters (this needs `predefined_worker_params` to be written under `params_lock`).
