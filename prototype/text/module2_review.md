# Module 2 review and integration tests (2026-12-04)

This document covers two things:

1. A review of the relay against **module 2** of *"Sugestões de trabalho para disciplina de Sistemas em Tempo Real"* (`sugestao_trabalho_str.pdf`). It lists what was changed and where, and why.
2. The new **integration test suite**. It drives the real relay binary with mocks of the modules around it (1b, 3, 4 and 6).

It follows on from `text/review.md` (2026-12-03). That file's items are still valid. Where this document closes one of its open items, it says so.

---

## 1. What module 2 must do (from the PDF)

> *Módulo 2 – Identificação de curto-circuito IEC e funções de proteção em tempo real:* read every broadcast measurement packet sent by module 1a/1b and, from them, identify whether a short circuit is happening.

| Req. | Text (paraphrased) | Status before | Status now | Where |
|---|---|---|---|---|
| (a) | Analyse functions **50 and 51** in parallel, in real time | Done | Done | `utils/source/functions.c` |
| (b) | Support **more than one IED**, with one checking module per IED | Done (one worker thread per IED) | Done | `threads/source/pcap_thread.c` (`get_or_spawn`), `worker_thread.c` |
| (c) | On a protection event, **broadcast a packet** naming the event and the device | Partly: a packet on *every* tripped sample, not per event, and it doesn't say which function changed | **Done**: one `start` packet per event, with `function` and `mcu_id` | `worker_thread.c` (`send_event`), `packets.c` |
| (d) | *(optional)* Identify the **end of the event** and broadcast it | Missing | **Done**: one `end` packet per event | same |

Requirements from the neighbouring modules that constrain module 2:

| Module | What it means for module 2 |
|---|---|
| 1a/1b (merging unit) | Sends JSON over **UDP broadcast** at least every **10 ms**, and at once on a large change. It samples at ≥ 4800 samples/s, and the value may be **instantaneous or RMS**. 1b simulates **several IEDs at once**. |
| 3 (monitor) | Receives module 2's packets and shows them *"while active"*. It needs both the start and the end of each event. |
| 4 (event filter) | Also reads module 1's packets, so it may share **the same UDP port on the same host**. |
| 6 (actuator) | Receives a broadcast UDP packet and opens its breaker. The whole path from **trip request to trip must take under 10 ms**, so module 2's share must be small. |

---

## 2. Findings and changes

Each item gives **where**, **what was wrong**, **what changed**, and **why this way**.

### F1. Timestamp units: most packets would have been dropped (critical, fixed)

- **Where:** `utils/include/functions.h` (`TIMESTAMP_TO_SEC`, `DT_LIM`), `utils/include/common.h` (`timestamp`), `utils/source/packets.c` (`get_int64`), `python_code/relay_model.py`.
- **Problem:** `TIMESTAMP_TO_SEC` was `1.0`, so `ts` was read as **seconds**. Module 1 sends at least every 10 ms, which leaves two choices:
  - If the IED sends `ts` in seconds, about 99 of every 100 packets carry the same `ts`. The worker drops any packet whose `ts` is not newer, so the relay would see roughly one sample per second.
  - If the IED sends milliseconds (the natural choice on a microcontroller, e.g. `millis()`), the relay reads each 10 ms step as 10 s. The 51 function then integrates **1000× too fast**. For example, an 11 A load (m = 1.1, IEC trip time 36.7 s) trips within a few packets.
  
  `timestamp` was also `int32_t`, which can't hold an epoch time in ms (about 1.8·10¹²).
- **Change:**
  - `ts` is now **integer milliseconds**: `TIMESTAMP_TO_SEC = 1e-3`.
  - `timestamp` is `int64_t`.
  - The parser accepts any whole `ts` up to 2⁵³, the largest integer a JSON number holds exactly.
  - `DT_LIM` is now **2000 ms**. It is the largest sample gap the 51 function integrates across: 200 missed packets at 10 ms.
  - The worker idle timeout follows from it automatically (`DT_LIM·TIMESTAMP_TO_SEC + 30` = 32 s).
- **Why:** 10 ms packets need a timestamp finer than the period. Milliseconds are what an IED can easily produce, and 64 bits remove the 24-day wrap of a 32-bit ms counter.
  - **Agree on this with whoever builds module 1.** If they prefer µs, only `TIMESTAMP_TO_SEC`, `DT_LIM` and the model need to change.
- **Evidence:** I put the old values (`1.0`, `DT_LIM 40`) back as a test. **13 of the 14** integration tests failed. Even the "normal load" test tripped 51, because one IED carried 11 A.

### F2. One packet per event, plus end-of-event (requirements c and d, implemented)

- **Where:** `threads/source/worker_thread.c` (`send_event`, the worker loop), `utils/include/packets.h` (`struct output_packet`, `enum prot_function`, `enum prot_event`), `utils/source/packets.c` (`serialize_packet`).
- **Problem:** The worker broadcast a packet on **every sample** while either function was tripped (100 packets/s per faulted IED). The packet didn't say which function had changed, and nothing was sent when a fault cleared.
- **Change:** The worker compares each function's state before and after each sample. On every **edge** it sends one packet:

  ```json
  {"type":"protection_event","mcu_id":4,"ts":1796399968767,"function":50,
   "event":"start","trip":true,"result50":1,"result51":0,"current":300,"seq":0}
  ```

  | Field | Meaning |
  |---|---|
  | `type` | Always `"protection_event"`. It tells this packet apart from other traffic on 8080. |
  | `mcu_id` | The IED (requirement c: *"o dispositivo"*). |
  | `ts` | The `ts` of the measurement that caused the edge, in the IED's clock. |
  | `function` | `50` or `51`: which function changed. |
  | `event` | `"start"` or `"end"` (requirements c and d). |
  | `trip` | `true` if any function is tripped after this event. This is the single bit module 6 needs. |
  | `result50` / `result51` | The state of both functions. These are the old field names, kept so an existing consumer still parses the packet. |
  | `current` | The value that caused the event, for module 3's display. |
  | `seq` | A per-IED event counter. A gap in it shows that an event packet was lost. |

  The event is sent **before** the UI metrics are published under `slots_lock`, so the time-critical output never waits on the UI mutex.
- **Why edges rather than a stream:** The PDF asks for *"um pacote … identificando o evento"*: one packet per event. A stream also floods the network during a fault, exactly when the network matters most. The open risk is that one lost UDP packet loses the event (see O4).

### F3. Function 50 dropout ratio (hysteresis) (added)

- **Where:** `utils/include/functions.h` (`params50.dropout_ratio`), `utils/source/functions.c` (`process_func50`), defaulting to **0.95**.
- **Problem:** Once the output became event-based (F2), a current hovering around the 50 pickup would produce a `start`/`end` pair on almost every sample. Module 3 and module 6 would see chatter.
- **Change:** A tripped 50 clears only when `rms < 0.95 · pickup`. A value outside (0, 1] means no hysteresis, so a bad configuration fails safe.
- **Why:** Real overcurrent elements have a dropout (reset) ratio, typically 0.95. It's a standard feature and not a design decision, unlike *latching* (old item B14), which is still open.
- **Test:** `test_50_hysteresis_prevents_chatter` alternates 51 A and 49 A every 20 ms and expects exactly one `start` and one `end`. Removing the hysteresis makes this test fail, and only this one.

### F4. A long silence resets 51 (closes open item C2 from `review.md`)

- **Where:** `utils/source/functions.c` (`evaluate_overcurrent_protection`).
- **Problem:** `review.md` C2 noted that a gap longer than `DT_LIM` skipped the sample but *kept* the accumulator, while a worker restart reset it: two behaviours for the same situation. The previous code also cleared `tripped51` on any skipped sample. With edge events, that would have reported a false `end` event in the middle of a fault.
- **Change:**
  - When `dt > DT_LIM`, the accumulator and `tripped51` are reset. This is the same as a worker restart, and it does send an honest `end`.
  - When `dt <= 0` (this can't happen, since the worker drops old packets), the state is left as it is.
  - `dt` is now computed in 64 bits instead of through a `uint32_t` cast.
- **Why reset and not keep:** After 2 s with no data the relay doesn't know what the current was. Integrating the gap as if the last value had held could trip on a fault that was never measured. Keeping the old accumulator mixes two unrelated episodes. Restarting is the conservative choice, and it matches what a worker restart does.
- **Test:** `test_silence_longer_than_dt_lim_resets_51`. With a 3 s gap the IED does not trip. With a 1 s gap it does, because the gap is integrated.

### F5. Per-packet logging taken off the protection path

- **Where:** `utils/include/common.h` (`LOGWV`, `LOGPV`, `SCTR_VERBOSE`), `makefile` (`VERBOSE=1`), `pcap_thread.c`, `worker_thread.c`.
- **Problem:** Every packet was logged twice, once by the pcap thread and once by the worker. stderr is unbuffered, so that is two `write()` system calls per packet on the path whose budget is under 10 ms. At 100 IEDs × 100 packets/s that is 20,000 writes/s, and `err.txt` grows without bound.
- **Change:**
  - Per-packet lines ("Parsed …", "Got …", "Data is older …") are compiled out unless you build with `make VERBOSE=1`.
  - Events, errors, worker start and stop, and a final `STATS` line are always logged.
- **Why:** This is a minimal step towards the "proper logging" item in `text/todo`, without designing the whole logging system now.

### F6. Socket options: shared port and a larger buffer

- **Where:** `threads/source/pcap_thread.c` (`open_listen_socket`), `threads/include/pcap_thread.h` (`RECV_BUFFER_BYTES`).
- **What:**
  - `SO_REUSEADDR` was already set. It now has a comment saying why: on Linux it lets modules 3 and 4 bind port 5000 on the same machine and receive module 1's broadcast too. The test suite checks this.
  - The relay now asks for a **1 MiB** receive buffer and logs the size it gets. The kernel caps the request at `net.core.rmem_max`, which is 4 MiB on this machine.
- **Why the buffer:** Merging units are time-synchronised, so all IEDs send in the same instant: a burst of up to `MAXWORKERS` packets every 10 ms. Throughput measured here with the default buffer:

  | Send rate | Received |
  |---|---|
  | 20,000 packets/s | 60,000 / 60,000 |
  | 50,000 packets/s | 60,000 / 60,000 |
  | ≈ 100,000 packets/s (unpaced burst) | 59,983 / 60,000 |

  The relay itself is not the bottleneck, but losses start in bursts, which the larger buffer absorbs.

### F7. Network constants can be overridden at build time

- **Where:** `utils/include/common.h` (`LISTEN_PORT`, `BROADCAST_PORT`, `BROADCAST_ADDR`), `worker_thread.c` (`open_broadcast_socket` uses `inet_pton`), `makefile` (`DEFS=`).
- **Why:** On the substation VLAN the right destination is usually the subnet's broadcast address (e.g. `192.168.0.255`) rather than `255.255.255.255`. The test build also needs `127.255.255.255`, so that running the suite never sends packets onto the LAN.
- This is a stop-gap until the JSON config file on the todo list exists.

### F8. Machine-readable counters at shutdown

- **Where:** `threads/source/pcap_thread.c`, at the end of `pcap_thread`.
- **What:** On shutdown the relay logs one line: `[pcap] STATS rx=… parse_err=… old=… rejected=… queue_drops=… trips50=… trips51=…`.
- **Why:** The tests check internal behaviour that the UDP output can't show, such as whether every packet was received, how many were rejected, and how many duplicates were dropped. The line also helps when reading `err.txt` after a run.

### F9. Smaller fixes

- `ui/source/ui.c`: the timestamp `printf` formats now use `PRId64`.
- `sendto` errors are logged with the IED id (`LOGW`) instead of `perror`.
- `send_event` keeps its output buffer on its own stack, and the shared `buffer` in the worker loop is gone.

### Checked and left as is

- **The IEC formulas.** Trip: `t = k·TMS/(m^α − 1)`, with k = 0.14 and α = 0.02 (IEC 60255 Standard Inverse). Reset: `t_r = k_r·TMS/(1 − m²)`, with k_r = 13.5. Both are correct. The tests compare the relay's trip times with the closed form for m = 1.5, 2, 3 and 4 (8.597 s, 5.015 s, 3.151 s and 2.490 s), and they agree within one packet period.
- **"In parallel"** (requirement a). Each IED is evaluated by its own thread, and inside a worker 50 and 51 are both evaluated on every sample. Running 50 and 51 in separate threads would add synchronisation and latency without making anything more correct. This is worth explaining in the report, since the requirement could be read literally.
- **The threading and ownership model** from `review.md` (C1) is unchanged. The new tests confirm it under ThreadSanitizer.

---

## 3. Open items: decisions for you or the other module authors

| # | Item | Why it matters | Suggestion |
|---|---|---|---|
| O1 | **RMS or instantaneous?** Module 1 may send either. | 50 and 51 are defined on RMS (or on the fundamental phasor). Fed instantaneous samples, 50 trips on the peak, √2 too early, and 51 integrates a rectified sine. | Agree with module 1 that `current` is the **RMS of the last full cycle** (80 samples at 4800 S/s and 60 Hz). Not a 10 ms window: 10 ms is 0.6 of a 60 Hz cycle, so its RMS ripples with the phase. `mock_ied.py` does it this way. If module 1 insists on sending instantaneous values, the relay needs its own RMS stage per worker. |
| O2 | **Field names and phases.** The relay reads `id`, `ts` and `current`. Module 4's example filter is `IA > 300`, which suggests module 1 may send phase currents. | If module 1 sends `IA`/`IB`/`IC`, the relay rejects every packet (`parse_err`). | Fix the packet format with module 1's author. Per-phase protection means three 50/51 instances per IED (or at least the maximum phase for 50). The JSON config for field names on the todo list belongs here. |
| O3 | Latching (old B14) | A 50/51 trip clears when the current drops. In a real relay the trip output latches until it is reset. | Probably leave it, now that `end` events exist. Module 6 opens the breaker on `start` and doesn't reclose on `end` (that would be ANSI 79), so the mock actuator behaves this way. Say so in the report. |
| O4 | **A single event packet can be lost** (UDP) | If the `start` packet is lost, module 6 never trips. | IEC 61850 GOOSE solves this by retransmitting on change, at increasing intervals (e.g. 2, 4, 8 … ms), and then as a periodic heartbeat. `seq` is already in the packet, so receivers can de-duplicate. This is the most valuable next step for robustness. |
| O5 | Worker exits while tripped | If an IED goes silent during a fault, the worker exits 32 s later without an `end` event. | Decide whether "IED lost" should be its own event for module 3. |
| O6 | Out-of-order packets (old B13) | They are dropped, and the tests confirm it, including a late stale 900 A reading that must not trip. | Fine for a LAN. A reorder buffer would add latency. |
| O7 | Per-IED parameters (old B15) | Every IED uses `default_params`. | Belongs to the JSON config work. |
| O8 | Documentation | The PDF asks for a report following IEEE 830-2009, with requirements, diagrams and algorithms. | The requirement table above, the packet tables, the threading model in `CLAUDE.md` and the latencies measured in section 5 can go straight into it. |
| O9 | `make` builds the **UI** variant (`UI ?= 1`) | `CLAUDE.md` said the default was headless. | I updated `CLAUDE.md` to match the makefile. Change `UI ?= 0` if headless was what you meant. |

---

## 4. The integration test suite

### 4.1 Layout

```
python_code/
  sender.py         (unchanged) your original 10-packet smoke sender
  mock_ied.py       module 1b: N IEDs, 4800 S/s sine, 1-cycle RMS, 10 ms + send-on-change
  mock_listener.py  module 3 (Monitor) and module 6 (Actuator) on UDP 8080
  relay_model.py    reference model of functions.c (the test oracle) + IEC closed forms
  test_relay.py     unittest suite that runs the real binary between the mocks
```

```
 mock_ied (module 1b) ──UDP:5000──▶  relay (fresh process per test) ──UDP bcast:8080──▶  Monitor (module 3)
      │                                  ▲                                         Actuator (module 6)
      └──── broadcast: also read by ─────┘ module 4 stand-in bound on :5000             EventListener (test)
```

Only the Python standard library is used (no numpy), so the suite runs on any machine with Python 3.8 or later.

### 4.2 How a test decides "correct"

Three independent checks are used:

1. **Oracle.** `relay_model.py` re-implements the protection logic in Python: 50 with dropout, 51 with the IEC accumulator and reset, `DT_LIM`, and the dropping of old packets. Each test feeds the *same packet list* to the model and to the relay. Then `assert_matches_model` requires the same events per IED, the same `start`/`end` sequence, and the same `ts` within one packet period.
2. **The standard.** The 51 trip times are also compared with the closed-form IEC curve (`iec_trip_time`). A bug copied into both the C code and the model would still be caught there.
3. **The relay's counters.** The tests check the `STATS` line: every packet received, no queue overwrites, the exact number of parse errors, of old packets dropped, and of IEDs rejected.

The tests also fail on a non-zero exit status, a shutdown that hangs, or any sanitizer report in the relay's log.

### 4.3 Why this design

- **A fresh relay per test.** Workers keep state (the 51 accumulator, the last `ts`), so tests would otherwise affect each other. Start-up takes about 10 ms.
- **Accelerated time.** The relay only sees packet `ts`, so a 10 s scenario can be replayed in 0.5 s (`SPEED = 20`). The results are deterministic and the suite stays fast.
- **Real-time tests** are kept separate (`TestSystem`, marked `@slow`), because latency only means something at the real packet rate.
- **A realistic mock IED.** The mock synthesises the sampled sine (with phase and noise) and computes the one-cycle sliding RMS. It also sends extra packets on a large change, as module 1 must. The RMS ramp then delays 50/51 slightly, the way a real merging unit does, so the timing tolerances in the tests are real tolerances.
- **Paced sending, with a rate cap.** This tests the relay and not the kernel's socket buffer. The first version burst and lost about 3 % of packets, which is how F6 was found.
- **Loopback broadcast (127.255.255.255).** The test build and the broadcast mocks use it, so running the suite puts nothing on your Wi-Fi or LAN. Broadcast and `SO_REUSEADDR` still behave as they do on a real network.

### 4.4 The tests

**`TestProtection`** (accelerated time)

| Test | Scenario | Checks |
|---|---|---|
| `test_normal_load_produces_no_events` | 8 IEDs, 2–9 A with noise, 3 s | No events. All packets received, no parse errors. |
| `test_short_circuit_trips_50_only_on_the_faulted_ied` | 6 IEDs; IED 4 sees 300 A for 80 ms, then 0 A | Only IED 4 has events: `50 start`, then `50 end`. Detected ≤ 5 ms after the fault starts, thanks to module 1's send-on-change. Matches the model. |
| `test_51_trip_times_follow_the_iec_curve` | m = 1.5, 2, 3, 4 on four IEDs | Trip time within max(40 ms, 1 %) of the IEC value. A 51 `end` event when the current drops. No 50 trip. Matches the model. |
| `test_51_remembers_a_recent_overload` | 3 s at m = 2, a rest, then 3 s at m = 2. Rest of 10 s on one IED, 1 s on the other. | The 10 s rest resets fully (full reset takes 9 s), so no trip. The 1 s rest trips at the time predicted from `acc = 3/5.015 − 1/9`. This tests the reset curve, not only the trip curve. |
| `test_silence_longer_than_dt_lim_resets_51` | Overload with a 3 s gap and with a 1 s gap | F4: a 3 s gap means no trip; a 1 s gap trips. |
| `test_50_hysteresis_prevents_chatter` | 49 A and 51 A alternating every 20 ms | F3: exactly one `start` and one `end`. |
| `test_many_ieds_in_parallel_are_independent` | 30 IEDs: normal, overload (four levels) and short circuit (different times and sizes) | No cross-talk: the exact set of IEDs that trip, every event equal to the model's, no packet lost. |

**`TestRobustness`**

| Test | Scenario | Checks |
|---|---|---|
| `test_bad_and_foreign_packets_are_counted_and_ignored` | 21 bad datagrams, then valid packets with extra fields, then a fault | `parse_err` equals 21 exactly. The relay stays up and still trips. Unknown fields are ignored. The bad datagrams cover: empty, not JSON, binary, arrays, missing fields, wrong types, non-integer id and ts, NaN, infinity, ts > 2⁵³, id > int32, truncated JSON, a datagram larger than the 2 KiB buffer, and module 4/5-style JSON. |
| `test_duplicates_and_stale_packets_are_dropped` | Every packet sent twice, plus a late 900 A reading with an old `ts` | No events, and `old` equals the exact count. |
| `test_worker_limit_rejects_new_ieds_but_keeps_protecting` | 130 IEDs (`MAXWORKERS` = 128) | `rejected` = 6 (2 IEDs × 3 packets), and an existing IED still trips. Covers old review item C3. |
| `test_clean_shutdown_while_receiving` | SIGTERM during real-time traffic from 20 IEDs | Exit status 0 within 2 s. |

**`TestSystem`** (the other modules present)

| Test | Scenario | Checks |
|---|---|---|
| `test_broadcast_measurements_and_several_consumers` | The IED **broadcasts**. A module 4 stand-in is bound to the same port 5000. Monitor and Actuator both listen on 8080. | Module 4 receives every measurement too. Monitor sees the start and then the end. The Actuator opens on the 50 trip. |
| `test_trip_latency_in_real_time` *(slow)* | 4 IEDs at 100 Hz; IED 4 gets ten 50 ms faults | 10 trips. The latency from the measurement's `sendto` to the event's arrival is < 5 ms. |
| `test_stress_100_ieds_in_real_time` *(slow)* | 100 IEDs × 100 packets/s = **10,000 packets/s** for 5 s, with 10 faults | No packet lost, no queue overwrite, every event equal to the model's, p99 latency < 10 ms. |

### 4.5 Running it

```sh
cd prototype
make itest          # full suite (~36 s), builds binaries/relay_itest.exe headless
make itest-quick    # skips the two real-time tests (~18 s)
make itest-tsan     # suite against a ThreadSanitizer build
make itest-asan     # suite against an ASan + UBSan build
python3 python_code/test_relay.py --binary binaries/relay_itest.exe -v -k hysteresis   # one test
```

The suite refuses to start if something is already bound to UDP 5000, such as a relay you left running. A second relay would also receive the test packets and broadcast its own events.

You can also run the mocks by hand next to `make run`, as a demonstration:

```sh
python3 python_code/mock_listener.py &               # module 3 view
python3 python_code/mock_listener.py --actuator 2 &  # module 6 for IED 2
python3 python_code/mock_ied.py --ieds 3 --scenario mixed --broadcast
```

### 4.6 Results on this machine

| Run | Result |
|---|---|
| `make itest`, 3 runs in a row | 14/14 each time |
| `make itest-tsan` | 14/14, no ThreadSanitizer report |
| `make itest-asan` | 14/14, no ASan, UBSan or LeakSanitizer report |
| Trip latency, 4 IEDs | median ≈ 0.3 ms, max ≈ 0.4 ms |
| Stress, 10k packets/s | median ≈ 0.1–0.16 ms, p99 ≈ 0.13–0.24 ms, max ≈ 0.3 ms, 0 packets lost |

Latency here is measured from just before the IED mock's `sendto` until the event arrives at the listener. It includes both UDP hops on loopback and the Python listener's own wake-up time, so it is an upper bound on the relay's share. That leaves module 6 almost all of its 10 ms budget. Over a real switch, add the network delay, which is typically tens of µs on a LAN.

**Do the tests catch real bugs?** I broke the relay on purpose twice and restored it each time:

| Mutation | Result |
|---|---|
| Original timestamp units (s, `DT_LIM 40`) | 13 of 14 tests fail |
| 50 hysteresis removed | exactly 1 test fails (the chatter test) |

---

## 5. Files changed

| File | Change |
|---|---|
| `utils/include/common.h` | `timestamp` is now `int64_t`; port and broadcast address can be overridden; `LOGWV`/`LOGPV` verbose logging (F1, F5, F7) |
| `utils/include/functions.h`, `utils/source/functions.c` | ms time base and `DT_LIM 2000`; 50 dropout ratio; 51 reset on a long gap (F1, F3, F4) |
| `utils/include/packets.h`, `utils/source/packets.c` | event packet format; `get_int64` for `ts` (F1, F2) |
| `threads/source/worker_thread.c` | `send_event` sends one packet per edge, before the metrics are published; broadcast address via `inet_pton` (F2, F7) |
| `threads/source/pcap_thread.c`, `threads/include/pcap_thread.h` | 1 MiB `SO_RCVBUF`; `STATS` line at shutdown; per-packet log made verbose-only (F5, F6, F8) |
| `ui/source/ui.c` | `PRId64` formats (F9) |
| `makefile` | `VERBOSE=1`, `DEFS=`, `itest`, `itest-quick`, `itest-tsan`, `itest-asan`; `clean` also removes the test binary |
| `python_code/mock_ied.py`, `mock_listener.py`, `relay_model.py`, `test_relay.py` | new (section 4) |
| `CLAUDE.md` | updated for the above |

`python_code/sender.py` is unchanged and still works, since its random `ts` values are simply read as ms.
