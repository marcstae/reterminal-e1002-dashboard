"""The firmware's downloads (net.cpp with the ESP32 core's real HTTPClient) against a server that misbehaves on purpose.
   python3 tests/test_net.py    NET_CPP=<file> tests another version of net.cpp"""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import shutil
import socket
import subprocess
import threading
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "host/build/net"
CORE = max(Path.home().glob("Library/Arduino15/packages/esp32/hardware/esp32/*"))
NET = Path(os.environ.get("NET_CPP", ROOT / "firmware/eink_dashboard/net.cpp"))


def build():
    OUT.mkdir(parents=True, exist_ok=True)
    for name in ("WString", "Print", "Stream", "StreamString"):  # copied: beside the core's Arduino.h they would use that one
        for ext in (".h", ".cpp"):
            shutil.copy(CORE / "cores/esp32" / (name + ext), OUT)
    shutil.copy(CORE / "cores/esp32/Printable.h", OUT)
    for ext in (".h", ".cpp"):
        shutil.copy(CORE / "libraries/HTTPClient/src" / ("HTTPClient" + ext), OUT)
    shutil.copy(NET, OUT / "net.cpp")
    cc = ["clang++", "-std=c++17", "-g", "-O1", "-fsanitize=address,undefined", "-w", f"-I{ROOT}/tests/net", f"-I{OUT}",
          f"-I{ROOT}/firmware/eink_dashboard"]
    src = [OUT / f"{n}.cpp" for n in ("WString", "Print", "Stream", "StreamString", "HTTPClient", "net")] + [ROOT / "tests/net/main.cpp"]
    with ThreadPoolExecutor() as pool:
        list(pool.map(lambda s: subprocess.run([*cc, "-c", s, "-o", OUT / (s.stem + ".o")], check=True), src))
    subprocess.run([*cc, *(OUT / (s.stem + ".o") for s in src), "-o", OUT / "net"], check=True)


def body(host, path):
    return f"body of {host}{path} ".encode() + b"x" * 9000


class Server:
    """Answers by path; `seen` = (connection, host, path, all headers) of every request."""

    def __init__(self):
        self.seen, self.count = [], {}
        self.sock = socket.create_server(("127.0.0.1", 0))
        threading.Thread(target=self.accept, daemon=True).start()

    def accept(self):
        n = 0
        while True:
            try:
                conn, _ = self.sock.accept()
            except OSError:
                return
            n += 1
            threading.Thread(target=self.serve, args=(conn, n), daemon=True).start()

    def serve(self, conn, n):
        conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        try:
            data = b""
            while True:
                while b"\r\n\r\n" not in data:
                    more = conn.recv(4096)
                    if not more:
                        return conn.close()
                    data += more
                head, data = data.split(b"\r\n\r\n", 1)
                lines = head.decode().split("\r\n")
                path = lines[0].split()[1]
                host = next(x[6:] for x in lines if x.startswith("Host: "))
                again = any(s[0] == n for s in self.seen)
                self.seen.append((n, host, path, head.decode()))
                self.count[path] = self.count.get(path, 0) + 1
                if not self.answer(conn, host, path, again):
                    return conn.close()
        except OSError:
            conn.close()

    def answer(self, conn, host, path, again):
        """False = close the connection."""
        b = body(host, path)
        say = lambda status, *h: conn.sendall("\r\n".join([f"HTTP/1.1 {status}", *h, "", ""]).encode())
        if path.startswith("/chunked"):
            say("200 OK", "Transfer-Encoding: chunked", "Connection: keep-alive")
            for i in range(0, len(b), 4000):
                part = b[i:i + 4000]
                conn.sendall(b"%x\r\n%s\r\n" % (len(part), part))
            conn.sendall(b"0\r\n")
            if "late" in path:  # the last line break comes when the client is already on its way to the next request
                time.sleep(0.15)
            conn.sendall(b"\r\n")
            return True
        if path == "/close":
            say("200 OK", f"Content-Length: {len(b)}", "Connection: close")
            conn.sendall(b)
            return False
        if path == "/hangup":  # promises to stay, then leaves
            say("200 OK", f"Content-Length: {len(b)}")
            conn.sendall(b)
            return False
        if path == "/once" and again:  # leaves exactly when the next request on this connection arrives
            return False
        if path == "/dead":
            return False
        if path == "/missing":  # the long error page trickles in
            page = b"HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nevil" * 50
            say("404 Not Found", f"Content-Length: {len(page)}")
            for i in range(0, len(page), 500):
                conn.sendall(page[i:i + 500])
                time.sleep(0.02)
            return True
        if path == "/cut" or path == "/cutonce" and self.count[path] == 1:
            say("200 OK", f"Content-Length: {len(b)}")
            conn.sendall(b[:5000])
            return False
        if path == "/huge":
            b = b * 20
        if path == "/empty":
            b = b""
        if path == "/zip":
            b = b"\x1f\x8b" + b
        if path == "/feed":
            b = b"body <item>1</item>" + b * 5
        if path == "/moved":
            say("302 Found", "Location: https://other.test/ok", "Content-Length: 0")
            return True
        if path == "/old":
            conn.sendall(b"HTTP/1.0 200 OK\r\n\r\n" + b)
            return False
        if path == "/silent" and again:
            time.sleep(17)
            return False
        say("200 OK", f"Content-Length: {len(b)}")
        conn.sendall(b)
        return True


class NetTest(unittest.TestCase):
    def run_net(self, *args):
        server = Server()
        env = dict(os.environ, NET_PORT=str(server.sock.getsockname()[1]), ASAN_OPTIONS="detect_leaks=0")
        t0 = time.time()
        proc = subprocess.run([OUT / "net", *args], env=env, capture_output=True, text=True, timeout=60)
        self.seconds = time.time() - t0
        self.assertEqual(proc.returncode, 0, proc.stderr)
        server.sock.close()
        self.seen, self.log = server.seen, proc.stderr
        return proc.stdout.splitlines()

    def good(self, line, url, n=None):
        host, path = url.split("//")[1].split("/", 1)
        want = body(host, "/" + path)
        self.assertEqual(line, f"ok {n or len(want)} {want[:24].decode()}")

    def connections(self):
        return [s[0] for s in self.seen]

    def test_wake_up(self):
        """A usual wake-up: 7 downloads from 4 servers over 4 connections, credentials only at the update server."""
        ota, srf = "https://ota.test", "https://www.srf.test"
        urls = [f"{ota}/presence", f"{ota}/manifest", "https://weather.test/ok", "https://cal.test/chunked",
                f"{srf}/chunked1", f"{srf}/chunked2", f"{srf}/photo"]
        out = self.run_net(*("secret:" + u if ota in u else u for u in urls))
        for line, url in zip(out, urls, strict=True):
            self.good(line, url)
        self.assertEqual(self.connections(), [1, 1, 2, 3, 4, 4, 4])
        for _, host, _, head in self.seen:
            self.assertEqual("token" in head, host == "ota.test", head)
            self.assertEqual(head.count("X-Secret"), host == "ota.test", head)

    def test_header_not_kept(self):
        """The same server without the token: the header of the request before must be gone."""
        self.run_net("secret:https://ota.test/ok", "https://ota.test/ok", "secret:https://ota.test/ok")
        self.assertEqual(["token" in s[3] for s in self.seen], [True, False, True])

    def test_login_in_url(self):
        """A calendar link with user:password: the login goes nowhere else."""
        self.run_net("https://me:pw@cal.test/ok", "https://www.srf.test/ok", "https://www.srf.test/ok")
        self.assertEqual(["Authorization" in s[3] for s in self.seen], [True, False, False])

    def test_connection_ends(self):
        """However the server ends a connection, the next request works and nothing is asked more often than needed."""
        for first in ("close", "hangup", "old", "chunkedlate"):
            for gap in ("0", "300"):
                with self.subTest(first=first, gap=gap):
                    urls = [f"https://a.test/{first}", "https://a.test/ok", "https://a.test/chunked"]
                    out = self.run_net(urls[0], "wait:" + gap, *urls[1:])
                    for line, url in zip(out, urls, strict=True):
                        self.good(line, url)
                    self.assertLessEqual(len(self.seen), 4)

    def test_closed_while_asking(self):
        """The server closes at the moment of the second request: once more at once, without the 500 ms pause."""
        out = self.run_net("https://a.test/ok", "https://a.test/once", "https://a.test/ok")
        self.assertEqual([x[:2] for x in out], ["ok"] * 3)
        self.assertEqual(self.connections(), [1, 1, 2, 2])
        self.assertNotIn("error", self.log)

    def test_update_after_closed(self):
        """The firmware file (one try only) also survives a connection that was closed; its bytes come once."""
        out = self.run_net("secret:https://ota.test/ok", "stream:https://ota.test/once")
        self.good(out[1], "https://ota.test/once")

    def test_error_page(self):
        """The rest of an error page (here a forged answer) is never taken for the answer to the next request."""
        out = self.run_net("https://a.test/ok", "https://a.test/missing", "https://a.test/ok", "https://a.test/ok")
        self.assertEqual(out[1], "fail 0 ")
        for i in (0, 2, 3):
            self.good(out[i], "https://a.test/ok")
        self.assertEqual(self.connections(), [1, 1, 2, 2])

    def test_partial_answers(self):
        """Cut, too big, empty, compressed or only read up to a marker: the next request starts on a new connection."""
        for path, how, ok in (("cut", "", False), ("cutonce", "", True), ("huge", "", False), ("empty", "", False),
                              ("zip", "", False), ("feed", "until:", True), ("dead", "", False)):
            with self.subTest(path=path):
                out = self.run_net("https://a.test/ok", f"{how}https://a.test/{path}", "https://a.test/ok")
                self.assertEqual(out[1].startswith("ok"), ok, out)
                self.good(out[2], "https://a.test/ok")
                self.assertLessEqual(sum(s[2] == "/" + path for s in self.seen), 3)

    def test_redirect(self):
        """To another server and back; with the token redirects are not followed."""
        out = self.run_net("https://a.test/moved", "https://a.test/ok", "secret:https://a.test/moved", "https://a.test/ok")
        self.good(out[0], "https://other.test/ok")
        self.good(out[1], "https://a.test/ok")
        self.assertEqual(out[2], "fail 0 ")
        self.good(out[3], "https://a.test/ok")
        self.assertFalse([s for s in self.seen if s[1] == "other.test" and "token" in s[3]])

    def test_silent_server(self):
        """No answer on the kept connection: after the 15 s timeout a new one answers."""
        out = self.run_net("https://a.test/ok", "https://a.test/silent")
        self.good(out[1], "https://a.test/silent")
        self.assertLess(self.seconds, 20)

    def test_prefer_cache(self):
        """Someone came home: the cached copy without any request, but online without a usable one."""
        a = "fetch:https://a.test/ok"
        out = self.run_net("prefer:", a, a, "online:", a, "fetch:https://a.test/dead", "prefer:", "fetch:https://a.test/dead")
        self.assertEqual([x.split(" of")[0] for x in out],
                         ["ok 9018 body", "ok 9018 body", "ok 9018 body", "ok cached 9018 body", "ok 9018 body"])
        self.assertEqual([s[2] for s in self.seen], ["/ok", "/ok", "/dead", "/dead", "/dead"])
        out = self.run_net(a, "spoil:", "prefer:", a, a)
        self.assertEqual([x[:7] for x in out], ["ok 9018"] * 3)
        self.assertEqual(len(self.seen), 2)


if __name__ == "__main__":
    build()
    unittest.main()
