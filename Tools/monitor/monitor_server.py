"""Local monitoring server for the game worlds.

Game processes (worlds) connect over TCP and send newline-delimited JSON messages
(see PROTOCOL.md). The server keeps the latest state of every world and every zone
(village / field) and serves a dashboard at http://127.0.0.1:8080 that updates live
through Server-Sent Events.

    python monitor_server.py                 # ingest :7770, dashboard :8080
    python monitor_server.py --http-port 9000

Only the Python standard library is used.
"""

import argparse
import collections
import json
import os
import socketserver
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PROTOCOL_VERSION = 1
MAX_LINE = 1 << 20          # one message may not exceed 1 MiB
EVENT_HISTORY = 300
STALE_SECONDS = 5.0         # connected but no snapshot for this long -> "stale"
HERE = os.path.dirname(os.path.abspath(__file__))


class MonitorState:
    """All received state. Every access goes through the lock; `version` bumps on change
    so the SSE stream only pushes when something actually happened."""

    def __init__(self):
        self.lock = threading.Condition()
        self.version = 0
        self.started = time.time()
        self.worlds = {}                     # world id -> dict
        self.events = collections.deque(maxlen=EVENT_HISTORY)
        self.total_messages = 0
        self.total_bytes = 0
        self.total_errors = 0
        self._rate_window = collections.deque()   # (time, bytes) of the last few seconds

    # ---- helpers (call with the lock held)
    def _touch(self):
        self.version += 1
        self.lock.notify_all()

    def _world(self, world_id):
        w = self.worlds.get(world_id)
        if w is None:
            w = {
                "id": world_id, "name": world_id, "connected": False, "transport": None,
                "peer": None, "pid": None, "build": None, "protocol": None,
                "connected_at": None, "last_seen": None, "last_snapshot": None,
                "scene": None, "player": None, "uptime": None, "zones": {},
                "messages": 0, "bytes": 0, "errors": 0, "seq_gaps": 0, "last_seq": None,
            }
            self.worlds[world_id] = w
        return w

    def _log(self, world_id, name, data, level="info"):
        self.events.append({"time": time.time(), "world": world_id, "name": name,
                            "level": level, "data": data})

    # ---- ingest
    def handle_message(self, msg, size, transport, peer):
        """Applies one decoded message. Returns the world id it belonged to (or None)."""
        now = time.time()
        with self.lock:
            self.total_messages += 1
            self.total_bytes += size
            self._rate_window.append((now, size))
            if not isinstance(msg, dict) or not isinstance(msg.get("type"), str) \
                    or not isinstance(msg.get("world"), str) or not msg["world"]:
                self.total_errors += 1
                self._log(None, "protocol.invalid", {"peer": peer, "reason": "type/world missing"}, "warn")
                self._touch()
                return None

            w = self._world(msg["world"])
            w["messages"] += 1
            w["bytes"] += size
            w["last_seen"] = now
            w["peer"] = peer
            w["transport"] = transport
            seq = msg.get("seq")
            if isinstance(seq, int):
                # a hello starts a new connection; earlier messages were dropped on purpose
                if msg["type"] != "hello" and w["last_seq"] is not None and seq > w["last_seq"] + 1:
                    w["seq_gaps"] += seq - w["last_seq"] - 1
                w["last_seq"] = seq
            if transport == "http":
                w["connected"] = True        # HTTP senders are "online" while they keep posting

            kind = msg["type"]
            if kind == "hello":
                w.update(connected=True, connected_at=now, name=msg.get("world_name") or w["name"],
                         pid=msg.get("pid"), build=msg.get("build"), protocol=msg.get("protocol"),
                         last_seq=seq if isinstance(seq, int) else None)
                if msg.get("protocol") != PROTOCOL_VERSION:
                    self._log(w["id"], "protocol.version", {"got": msg.get("protocol"),
                                                            "expected": PROTOCOL_VERSION}, "warn")
                self._log(w["id"], "world.connected", {"peer": peer, "pid": msg.get("pid")})
            elif kind == "snapshot":
                self._apply_snapshot(w, msg, now)
            elif kind == "event":
                data = {k: v for k, v in msg.items() if k not in ("type", "world", "seq", "name", "t")}
                self._log(w["id"], str(msg.get("name", "event")), data)
            elif kind == "bye":
                w["connected"] = False
                self._log(w["id"], "world.bye", {})
            else:
                w["errors"] += 1
                self.total_errors += 1
                self._log(w["id"], "protocol.unknown_type", {"type": kind}, "warn")
            self._touch()
            return w["id"]

    def _apply_snapshot(self, w, msg, now):
        w["last_snapshot"] = now
        w["scene"] = msg.get("scene")
        w["player"] = msg.get("player")
        w["uptime"] = msg.get("t")
        seen = set()
        for z in msg.get("zones") or []:
            if not isinstance(z, dict) or not isinstance(z.get("id"), str):
                w["errors"] += 1
                continue
            z = dict(z)
            z["active"] = True
            z["last_update"] = now
            w["zones"][z["id"]] = z
            seen.add(z["id"])
        # zones the world no longer simulates keep their last known state, marked inactive
        for zid, z in w["zones"].items():
            if zid not in seen:
                z["active"] = False

    def disconnected(self, world_id, peer, reason):
        with self.lock:
            w = self.worlds.get(world_id)
            if w and w["peer"] == peer and w["transport"] == "tcp":
                if w["connected"]:          # after a "bye" the close is expected, not news
                    self._log(world_id, "world.disconnected", {"reason": reason})
                w["connected"] = False
                for z in w["zones"].values():
                    z["active"] = False
                self._touch()

    def line_error(self, peer, reason):
        with self.lock:
            self.total_errors += 1
            self._log(None, "protocol.invalid", {"peer": peer, "reason": reason}, "warn")
            self._touch()

    # ---- export
    def export(self):
        now = time.time()
        with self.lock:
            while self._rate_window and now - self._rate_window[0][0] > 5.0:
                self._rate_window.popleft()
            span = 5.0
            rate_msgs = len(self._rate_window) / span
            rate_bytes = sum(b for _, b in self._rate_window) / span

            worlds = []
            totals = {"worlds": 0, "worlds_online": 0, "villages": 0, "fields": 0, "npcs": 0,
                      "mobs": 0, "mobs_alive": 0, "mobs_engaged": 0}
            for w in self.worlds.values():
                status = "offline"
                if w["connected"]:
                    fresh = w["last_snapshot"] is not None and now - w["last_snapshot"] < STALE_SECONDS
                    status = "online" if fresh else "stale"
                world = {k: v for k, v in w.items() if k != "zones"}
                world["status"] = status
                world["zones"] = sorted(w["zones"].values(),
                                        key=lambda z: (z.get("kind") != "village", z.get("id")))
                sums = {"villages": 0, "fields": 0, "npcs": 0, "mobs": 0, "mobs_alive": 0, "mobs_engaged": 0}
                for z in world["zones"]:
                    s = z.get("summary") or {}
                    if z.get("kind") == "village":
                        sums["villages"] += 1
                    elif z.get("kind") == "field":
                        sums["fields"] += 1
                    sums["npcs"] += int(s.get("npcs") or 0)
                    sums["mobs"] += int(s.get("mobs") or 0)
                    sums["mobs_alive"] += int(s.get("mobs_alive") or 0)
                    sums["mobs_engaged"] += int(s.get("mobs_engaged") or 0)
                world["totals"] = sums
                worlds.append(world)
                totals["worlds"] += 1
                totals["worlds_online"] += status != "offline"
                for k in sums:
                    totals[k] += sums[k]
            worlds.sort(key=lambda w: w["id"])
            return {
                "version": self.version,
                "server_time": now,
                "server_started": self.started,
                "protocol": PROTOCOL_VERSION,
                "traffic": {"messages": self.total_messages, "bytes": self.total_bytes,
                            "errors": self.total_errors, "msgs_per_sec": rate_msgs,
                            "bytes_per_sec": rate_bytes},
                "totals": totals,
                "worlds": worlds,
                "events": list(self.events)[-120:],
            }


STATE = MonitorState()


# ---------------------------------------------------------------------------
# TCP ingest: one connection per world, newline-delimited JSON
# ---------------------------------------------------------------------------
class IngestHandler(socketserver.StreamRequestHandler):
    def handle(self):
        peer = "%s:%d" % self.client_address
        world_id = None
        reason = "closed"
        try:
            while True:
                line = self.rfile.readline(MAX_LINE + 1)
                if not line:
                    break
                if len(line) > MAX_LINE:
                    STATE.line_error(peer, "message larger than %d bytes" % MAX_LINE)
                    reason = "oversized message"
                    break
                text = line.strip()
                if not text:
                    continue
                try:
                    msg = json.loads(text.decode("utf-8"))
                except (UnicodeDecodeError, json.JSONDecodeError) as e:
                    STATE.line_error(peer, "bad json: %s" % e)
                    continue
                wid = STATE.handle_message(msg, len(line), "tcp", peer)
                world_id = wid or world_id
        except (ConnectionResetError, ConnectionAbortedError):
            reason = "reset"
        if world_id:
            STATE.disconnected(world_id, peer, reason)


class IngestServer(socketserver.ThreadingTCPServer):
    daemon_threads = True
    allow_reuse_address = True


# ---------------------------------------------------------------------------
# HTTP: dashboard, JSON API, SSE stream, and an HTTP ingest alternative
# ---------------------------------------------------------------------------
class WebHandler(BaseHTTPRequestHandler):
    server_version = "WorldMonitor/1"

    def log_message(self, fmt, *args):
        pass   # keep the console for connection logs only

    def _send(self, code, body, ctype):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("Access-Control-Allow-Origin", "*")   # dashboard opened as a local file
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        path = self.path.split("?", 1)[0]
        if path in ("/", "/index.html", "/monitor.html"):
            with open(os.path.join(HERE, "monitor.html"), "rb") as f:
                self._send(200, f.read(), "text/html; charset=utf-8")
        elif path == "/api/state":
            body = json.dumps(STATE.export(), ensure_ascii=False).encode("utf-8")
            self._send(200, body, "application/json; charset=utf-8")
        elif path == "/api/stream":
            self._stream()
        else:
            self._send(404, b"not found", "text/plain")

    def do_POST(self):
        # Worlds that cannot keep a TCP connection may POST the same messages instead:
        # a single JSON object, a JSON array, or newline-delimited JSON.
        if self.path.split("?", 1)[0] != "/api/ingest":
            self._send(404, b"not found", "text/plain")
            return
        length = int(self.headers.get("Content-Length") or 0)
        if length <= 0 or length > MAX_LINE * 4:
            self._send(413, b"bad length", "text/plain")
            return
        raw = self.rfile.read(length)
        peer = "%s:%d" % self.client_address
        try:
            text = raw.decode("utf-8").strip()
            if text.startswith("["):
                msgs = json.loads(text)
            else:
                msgs = [json.loads(l) for l in text.splitlines() if l.strip()]
        except (UnicodeDecodeError, json.JSONDecodeError) as e:
            STATE.line_error(peer, "bad json: %s" % e)
            self._send(400, b"bad json", "text/plain")
            return
        accepted = sum(1 for m in msgs if STATE.handle_message(m, len(raw) // max(1, len(msgs)), "http", peer))
        self._send(200, json.dumps({"accepted": accepted}).encode(), "application/json")

    def _stream(self):
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Connection", "keep-alive")
        self.send_header("Access-Control-Allow-Origin", "*")
        self.end_headers()
        seen = -1
        try:
            while True:
                with STATE.lock:
                    STATE.lock.wait_for(lambda: STATE.version != seen, timeout=1.0)
                    seen = STATE.version
                # push at least once a second so "n seconds ago" and stale detection stay current
                data = json.dumps(STATE.export(), ensure_ascii=False)
                self.wfile.write(("data: %s\n\n" % data).encode("utf-8"))
                self.wfile.flush()
                time.sleep(0.2)   # coalesce bursts (events + snapshot) into one push
        except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
            pass


def main():
    ap = argparse.ArgumentParser(description="World monitoring server")
    ap.add_argument("--host", default="127.0.0.1", help="bind address (default: local PC only)")
    ap.add_argument("--ingest-port", type=int, default=7770, help="TCP port the game worlds connect to")
    ap.add_argument("--http-port", type=int, default=8080, help="dashboard port")
    args = ap.parse_args()

    ingest = IngestServer((args.host, args.ingest_port), IngestHandler)
    web = ThreadingHTTPServer((args.host, args.http_port), WebHandler)
    web.daemon_threads = True
    threading.Thread(target=ingest.serve_forever, daemon=True).start()
    print("ingest   tcp://%s:%d  (newline-delimited JSON)" % (args.host, args.ingest_port))
    print("dashboard http://%s:%d" % (args.host, args.http_port))
    try:
        web.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        ingest.shutdown()


if __name__ == "__main__":
    main()
