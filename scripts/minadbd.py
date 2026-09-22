#!/usr/bin/env python3
"""minadbd — a userspace adbd stand-in for the host dev loop.

Spe enough of the adb DEVICE-side wire protocol (A_CNXN/A_OPEN/A_OKAY/
A_WRTE/A_CLSE, no AUTH) for a host adb server that did `adb connect
localhost:5555` to treat THIS machine as a device:

  shell:/shell:v2,/exec:/exec-out:   spawned on the host with the CDROID
                                     shim dir first in PATH, so `adb shell
                                     settings|pm|am|dumpsys|...` answers
                                     from outX64-Debug/src/cmds
  tcp:<port>                          raw stream relay to loopback — this is
                                      what `adb forward tcp:N tcp:18888`
                                      rides on to reach the ARTEMIS helper
  sync:                               STAT/SEND/DONE/QUIT (+RECV) with
                                      "/data/..." remapped into
                                      $CDROID_DATA_DIR so the shims and the
                                     pushed files agree on one root

The production story uses the real buildroot adbd; this exists so the
server-host dev loop runs without one. Auth is simply never requested —
the adb client accepts a device that never sends A_AUTH.
"""
import os
import socket
import struct
import subprocess
import sys
import threading
import zlib

LISTEN_PORT = int(os.environ.get("MINADBD_PORT", "5555"))
DATA_ROOT = os.environ.get("CDROID_DATA_DIR", "/tmp/cdroid-artemis-dev")
SHIM_DIR = os.environ.get(
    "MINADBD_SHIM_DIR",
    os.path.join(os.path.dirname(__file__), "..", "outX64-Debug", "src", "cmds"),
)
IDENTITY = (
    "device::ro.product.name=cdroid ro.product.model=CDROID "
    "ro.product.device=cdroid features:shell_v2,exec_2"
)

# ---------------------------------------------------------------- framing

CMD_NAMES = {
    0x4e584e43: "CNXN", 0x4553504f: "OPEN", 0x59414b4f: "OKAY",
    0x45545257: "WRTE", 0x45534c43: "CLSE", 0x48545541: "AUTH",
}
NAME_CMDS = {v: k for k, v in CMD_NAMES.items()}
MAX_DATA = 0x40000  # 256K, the classic device maxdata


def pack(cmd, arg0, arg1, payload=b""):
    header = struct.pack(
        "<6I", cmd, arg0, arg1, len(payload),
        zlib.crc32(payload) & 0xFFFFFFFF, cmd ^ 0xFFFFFFFF)
    return header + payload


class Connection:
    """One adb socket: a reader thread dispatching by stream id, plus a
    write lock (the protocol is full-duplex but not concurrent-safe)."""

    def __init__(self, sock):
        self.sock = sock
        self.wlock = threading.Lock()
        self.streams = {}          # our local id -> Stream
        self.lock = threading.Lock()
        self.next_local = 1

    def send(self, cmd, arg0, arg1, payload=b""):
        with self.wlock:
            self.sock.sendall(pack(NAME_CMDS[cmd], arg0, arg1, payload))

    def alloc_stream(self, service, peer_id):
        local = self.next_local
        self.next_local += 1
        st = Stream(self, local, peer_id, service)
        with self.lock:
            self.streams[local] = st
        return st

    def serve(self):
        try:
            while True:
                header = self._read_exactly(24)
                (cmd, arg0, arg1, dlen, crc, magic) = struct.unpack("<6I", header)
                if cmd != magic ^ 0xFFFFFFFF or dlen > MAX_DATA * 2:
                    break
                payload = self._read_exactly(dlen) if dlen else b""
                if zlib.crc32(payload) & 0xFFFFFFFF != crc:
                    pass  # tolerate — adb crcs are advisory in practice
                name = CMD_NAMES.get(cmd)
                if name == "CNXN":
                    self.send("CNXN", 0x01000001, MAX_DATA, IDENTITY.encode())
                elif name == "OPEN":
                    service = payload.decode("utf-8", "replace")
                    st = self.alloc_stream(service, arg0)
                    self.send("OKAY", st.local, arg0)
                    threading.Thread(target=st.run, daemon=True).start()
                elif name == "WRTE":
                    with self.lock:
                        st = self.streams.get(arg1)
                    if st is not None:
                        self.send("OKAY", arg1, arg0)   # flow-control ack
                        st.on_data(payload)
                elif name == "OKAY":
                    with self.lock:
                        st = self.streams.get(arg1)
                    if st is not None:
                        st.on_okay()
                elif name == "CLSE":
                    with self.lock:
                        st = self.streams.pop(arg1, None)
                    if st is not None:
                        st.close_local()
        except (ConnectionError, OSError):
            pass
        finally:
            with self.lock:
                streams = list(self.streams.values())
                self.streams.clear()
            for st in streams:
                st.close_local()

    def _read_exactly(self, n):
        buf = b""
        while len(buf) < n:
            chunk = self.sock.recv(n - len(buf))
            if not chunk:
                raise ConnectionError("peer closed")
            buf += chunk
        return buf


class Stream:
    """One service stream. run() executes the service; data from the client
    arrives via on_data() into a buffer consumed by the service."""

    def __init__(self, conn, local, peer, service):
        self.conn = conn
        self.local = local
        self.peer = peer
        self.service = service
        self.rx = bytearray()
        self.rx_sem = threading.Semaphore(0)
        self.closed = False

    # ---- client->device plumbing ----
    def on_data(self, payload):
        self.rx.extend(payload)
        self.rx_sem.release()

    def on_okay(self):
        pass  # single-writer flows need no window management here

    def close_local(self):
        if not self.closed:
            self.closed = True
            self.rx_sem.release()

    def read(self, n=-1, timeout=None):
        """Blocking read from the client (stdin of the service)."""
        while True:
            if self.rx:
                if n < 0 or n >= len(self.rx):
                    out = bytes(self.rx)
                    del self.rx[:]
                else:
                    out = bytes(self.rx[:n])
                    del self.rx[:n]
                return out
            if self.closed:
                return b""
            if not self.rx_sem.acquire(timeout=1.0 if timeout is None else timeout):
                if self.closed:
                    return b""

    def write(self, data):
        if self.closed:
            return
        for i in range(0, len(data), MAX_DATA):
            self.conn.send("WRTE", self.local, self.peer, data[i:i + MAX_DATA])

    def close(self):
        if not self.closed:
            self.closed = True
            try:
                self.conn.send("CLSE", self.local, self.peer)
            except (ConnectionError, OSError):
                pass
            with self.conn.lock:
                self.conn.streams.pop(self.local, None)

    # ---- services ----
    def run(self):
        try:
            if self.service.startswith("shell:v2,"):
                self.run_shell(self.service[len("shell:v2,"):], v2=True)
            elif self.service.startswith("shell:"):
                self.run_shell(self.service[len("shell:"):], v2=False)
            elif self.service.startswith("exec:") or self.service.startswith("exec-out:"):
                self.run_shell(self.service.split(":", 1)[1], v2=False, raw=True)
            elif self.service.startswith("sync:"):
                self.run_sync()
            elif self.service.startswith("tcp:"):
                self.run_tcp(int(self.service[4:]))
            else:
                self.close()
        except Exception as exc:  # noqa: BLE001 — a service must not kill the daemon
            print(f"minadbd: service {self.service!r} failed: {exc}", file=sys.stderr)
            self.close()

    def spawn(self, cmd):
        env = dict(os.environ)
        env["CDROID_DATA_DIR"] = DATA_ROOT
        env["PATH"] = os.path.abspath(SHIM_DIR) + ":" + env.get("PATH", "")
        return subprocess.Popen(
            cmd, shell=True, stdin=subprocess.PIPE,
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env)

    @staticmethod
    def pump(src, sink):
        try:
            while True:
                chunk = src()
                if not chunk:
                    break
                sink(chunk)
        except (ConnectionError, OSError):
            pass

    def run_shell(self, cmd, v2, raw=False):
        proc = self.spawn(cmd)

        def out_writer(data):
            if v2:
                self.write(b"\x01" + struct.pack("<I", len(data)) + data)
            else:
                self.write(data)

        def err_writer(data):
            if v2:
                self.write(b"\x02" + struct.pack("<I", len(data)) + data)
            else:
                self.write(data)  # legacy shell merges stderr

        def feed_stdin():
            while True:
                data = self.read()
                if not data:
                    break
                if proc.stdin is not None:
                    try:
                        proc.stdin.write(data)
                        proc.stdin.flush()
                    except (BrokenPipeError, OSError):
                        break

        threads = [
            threading.Thread(target=feed_stdin, daemon=True),
            threading.Thread(target=self.pump, args=(lambda: proc.stdout.read1(65536), out_writer), daemon=True),
            threading.Thread(target=self.pump, args=(lambda: proc.stderr.read1(65536), err_writer), daemon=True),
        ]
        for t in threads:
            t.start()
        code = proc.wait()
        for t in threads:
            t.join(timeout=2)
        if v2:
            self.write(b"\x03" + struct.pack("<I", 1) + bytes([code & 0xFF]))
        self.close()

    def run_tcp(self, port):
        try:
            up = socket.create_connection(("127.0.0.1", port), timeout=5)
        except OSError:
            self.close()
            return
        up.settimeout(None)

        def to_client():
            try:
                while True:
                    data = up.recv(65536)
                    if not data:
                        break
                    self.write(data)
            except OSError:
                pass
            self.close()

        threading.Thread(target=to_client, daemon=True).start()
        while True:
            data = self.read()
            if not data:
                break
            try:
                up.sendall(data)
            except OSError:
                break
        try:
            up.close()
        except OSError:
            pass

    # ---- sync (adb push/pull) ----
    def remap(self, path):
        # "/data/foo" -> "$DATA_ROOT/foo": one filesystem truth for pushes
        # and the shims' PackageDB/settingsstore (both keyed on the env).
        if path.startswith("/data/"):
            return os.path.join(DATA_ROOT, path[len("/data/"):])
        return path

    def sync_read(self, n):
        buf = b""
        while len(buf) < n:
            data = self.read()
            if not data:
                return buf
            if len(data) > n:
                extra = data[n:]
                buf += data[:n]
                # push back
                self.rx[:0] = extra
                return buf
            buf += data
        return buf

    def run_sync(self):
        while True:
            head = self.sync_read(8)
            if len(head) < 8:
                break
            req, length = head[:4], struct.unpack("<I", head[4:])[0]
            if req == b"STAT":
                path = self.sync_read(length).decode("utf-8", "replace")
                real = self.remap(path)
                try:
                    st = os.stat(real)
                    mode, size, mtime = st.st_mode, st.st_size, int(st.st_mtime)
                except OSError:
                    mode, size, mtime = 0, 0, 0
                self.write(b"STAT" + struct.pack("<3I", mode, size, mtime))
            elif req == b"SEND":
                path = self.sync_read(length).decode("utf-8", "replace").split(",")[0]
                real = self.remap(path)
                os.makedirs(os.path.dirname(real), exist_ok=True)
                crc = 0
                with open(real, "wb") as out:
                    while True:
                        head = self.sync_read(8)
                        if len(head) < 8:
                            return
                        kind, n = head[:4], struct.unpack("<I", head[4:])[0]
                        if kind == b"DATA":
                            data = self.sync_read(n)
                            out.write(data)
                            crc = zlib.crc32(data, crc) & 0xFFFFFFFF
                        elif kind == b"DONE":
                            break
                head = self.sync_read(8)  # QUIT-ish tail; be tolerant
                self.write(b"OKAY" + struct.pack("<I", crc))
            elif req == b"RECV":
                path = self.sync_read(length).decode("utf-8", "replace")
                real = self.remap(path)
                try:
                    crc = 0
                    with open(real, "rb") as inp:
                        while True:
                            data = inp.read(65536)
                            if not data:
                                break
                            crc = zlib.crc32(data, crc) & 0xFFFFFFFF
                            self.write(b"DATA" + struct.pack("<I", len(data)) + data)
                    self.write(b"DONE" + struct.pack("<I", crc))
                except OSError:
                    self.write(b"FAIL" + struct.pack("<I", 0))
            elif req == b"QUIT":
                break
        self.close()


def main():
    os.makedirs(DATA_ROOT, exist_ok=True)
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("127.0.0.1", LISTEN_PORT))
    srv.listen(16)
    print(f"minadbd: listening on 127.0.0.1:{LISTEN_PORT} "
          f"(data root {DATA_ROOT}, shims {os.path.abspath(SHIM_DIR)})", flush=True)
    while True:
        sock, _ = srv.accept()
        conn = Connection(sock)
        threading.Thread(target=conn.serve, daemon=True).start()


if __name__ == "__main__":
    main()
