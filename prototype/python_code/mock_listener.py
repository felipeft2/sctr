#!/usr/bin/env python3
"""Mocks for the modules that consume the relay's output (UDP 8080).

  * module 3 (monitor): shows every protection event and the trip state of
    each IED, the way the supervisory screen would;
  * module 6 (actuator): watches one IED and "opens its breaker" on the
    first trip start, reporting the delay since the event's packet arrived.

Both bind with SO_REUSEADDR, so several of them (and the real modules) can
run on one machine at the same time and all receive the broadcast.

    python3 mock_listener.py                 # monitor
    python3 mock_listener.py --actuator 3    # actuator for IED 3
"""

import argparse
import json
import socket
import threading
import time


class EventListener:
    """Collects relay events in a background thread.

    events: list of (wall_time, dict), in arrival order. wall_time comes from
    time.perf_counter(), the same clock Sender.play reports send times on.
    """

    def __init__(self, port=8080, host=''):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 20)
        self.sock.bind((host, port))
        self.sock.settimeout(0.1)
        self.events = []
        self.garbage = []
        self._lock = threading.Lock()
        self._stop = threading.Event()
        self._thread = threading.Thread(target=self._run, daemon=True)
        self._thread.start()

    def _run(self):
        while not self._stop.is_set():
            try:
                data = self.sock.recv(4096)
            except socket.timeout:
                continue
            except OSError:
                break
            now = time.perf_counter()
            try:
                ev = json.loads(data)
            except ValueError:
                with self._lock:
                    self.garbage.append(data)
                continue
            with self._lock:
                self.events.append((now, ev))
            self.on_event(now, ev)

    def on_event(self, wall_time, ev):
        """Override in a subclass to react to each event as it arrives."""

    def snapshot(self):
        with self._lock:
            return list(self.events)

    def by_ied(self):
        """{mcu_id: [(function, event, ts), ...]} in arrival order."""
        out = {}
        for _t, ev in self.snapshot():
            out.setdefault(ev['mcu_id'], []).append((ev['function'], ev['event'], ev['ts']))
        return out

    def wait_for(self, pred, timeout=2.0):
        """Wait until some event satisfies pred(ev); return (time, ev) or None."""
        end = time.perf_counter() + timeout
        while time.perf_counter() < end:
            for t, ev in self.snapshot():
                if pred(ev):
                    return t, ev
            time.sleep(0.005)
        return None

    def wait_quiet(self, quiet=0.3, timeout=5.0):
        """Wait until no new event has arrived for `quiet` seconds."""
        end = time.perf_counter() + timeout
        n = -1
        while time.perf_counter() < end:
            m = len(self.snapshot())
            if m == n:
                return
            n = m
            time.sleep(quiet)

    def close(self):
        self._stop.set()
        self._thread.join(1.0)
        self.sock.close()


class Monitor(EventListener):
    """Module 3 stand-in: prints events and keeps the trip state per IED."""

    def __init__(self, port=8080, quiet=False):
        self.state = {}
        self.quiet = quiet
        super().__init__(port)

    def on_event(self, wall_time, ev):
        st = self.state.setdefault(ev['mcu_id'], {50: False, 51: False})
        st[ev['function']] = ev['event'] == 'start'
        if not self.quiet:
            tripped = [f for f, on in st.items() if on]
            print(f"[monitor] IED {ev['mcu_id']:>3}  {ev['function']} {ev['event']:<5} "
                  f"ts={ev['ts']}  I={ev['current']:.1f} A  "
                  f"now tripped: {tripped or 'none'}", flush=True)


class Actuator(EventListener):
    """Module 6 stand-in: one breaker, opened by the first trip of its IED.

    It never closes the breaker on an "end" event: after a protection trip,
    reclosing is a separate decision (ANSI 79), not the relay's to make.
    """

    def __init__(self, ied_id, port=8080, quiet=False):
        self.ied_id = ied_id
        self.opened_at = None
        self.open_event = None
        self.quiet = quiet
        super().__init__(port)

    def on_event(self, wall_time, ev):
        if ev.get('mcu_id') != self.ied_id or self.opened_at is not None:
            return
        if ev.get('trip'):
            self.opened_at = wall_time
            self.open_event = ev
            if not self.quiet:
                print(f"[actuator {self.ied_id}] OPEN breaker "
                      f"(function {ev['function']}, ts={ev['ts']})", flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--port', type=int, default=8080)
    ap.add_argument('--actuator', type=int, metavar='IED',
                    help='act as module 6 for this IED instead of a monitor')
    args = ap.parse_args()
    lst = Actuator(args.actuator, args.port) if args.actuator is not None else Monitor(args.port)
    print(f'listening on UDP {args.port}, Ctrl-C to stop')
    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        pass
    finally:
        lst.close()


if __name__ == '__main__':
    main()
