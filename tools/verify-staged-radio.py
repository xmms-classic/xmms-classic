#!/usr/bin/env python3
"""Verify HTTP and HTTPS loopback radio playback with a staged player.

The check starts local loopback ICY stations, launches the staged launcher
with isolated settings under Xvfb and a file-backed ALSA output, and verifies
that both schemes produce requests, stay alive, and write non-empty decoded
PCM output. It never contacts a non-loopback station and is not part of normal
offline CI tests.
"""
from __future__ import annotations

import argparse
import io
import math
import os
import shutil
import signal
import socket
import socketserver
import ssl
import struct
import subprocess
import sys
import tempfile
import threading
import time
import wave
from pathlib import Path

CA_PEM = """-----BEGIN CERTIFICATE-----\nMIIDEjCCAfqgAwIBAgIUSMSr8l3S6RGxVQClhVCyjSQeBLwwDQYJKoZIhvcNAQEL\nBQAwKDEmMCQGA1UEAwwdWE1NUyBDbGFzc2ljIExvb3BiYWNrIFRlc3QgQ0EwIBcN\nMjYxMjI1MDIxNzAxWhgPMjA1NDA1MTIwMjE3MDFaMCgxJjAkBgNVBAMMHVhNTVMg\nQ2xhc3NpYyBMb29wYmFjayBUZXN0IENBMIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8A\nMIIBCgKCAQEAiqqzWRPEKUx7wOXACDNWLAoyLLhe20QKR/UwQ6TvjbgR3WCA0wfv\nxO2NZaHXFrn1oW2l3/Z8FYIN18FU0C1wKX1PgV70LUtaM242nduqBjmwFn/tlrU3\n2E/lSoD9zXfodEDDtItg3Gg77Z4yjeWcd3zCyP/0hdRn7SuzPj4xi3Zs2hSWot7t\nCM2vKP3oIbEtOH3fmNFOJKUleXrAC6HvLvFnVuzIgLT0z/u3nDp5S6uZKEoavqOO\n89G/yGTQdYzaBH8AVBX20z07FJ9OYwKXrjUgXddAkTsQfl+qmnNVg+S7yWmWP4Y5\nyOshwf+X+PJZ4llyjbTe4EqRNIItQ1FA/wIDAQABozIwMDAdBgNVHQ4EFgQUe47W\naggUOKXnxvB8JmCPHdOOaOwwDwYDVR0TAQH/BAUwAwEB/zANBgkqhkiG9w0BAQsF\nAAOCAQEAKM0fUrCPjmYE8CjH5aBwdC4eBwrBG61B6iEoZPrGo6sUHfUMIJpnkqdw\naJhwieqNzKmTTM1nlLfixzBHw+YVBxSvWAPaUU+FKNNrywDLjOJydtGj2VZGCeNw\ntNiocuy1pcM5+EAPd6ykRPYMIk76g2C7VyhUMgbKa++Sxfc1E/93s1ZV4BhecfA1\nG+r9dW4GwK+Quj5vpEKear5/BdBZiQ9Tq+e6kHFKgmwJTnqJ0ZL7R3eFBl3RO1Pw\n9iLX1u6nXETtduKCVjr+b1U8AUH70lgyrfqGz3ibafrNHvbzr6W5pZEMkXoMeC4c\n4AC9kyB3hD+cSA8IqTXBXyRqTN9QaQ==\n-----END CERTIFICATE-----\n"""
CERT_PEM = """-----BEGIN CERTIFICATE-----\nMIIDETCCAfmgAwIBAgIUXAjdgGz5tTNNQY87H/rSBEvksBUwDQYJKoZIhvcNAQEL\nBQAwKDEmMCQGA1UEAwwdWE1NUyBDbGFzc2ljIExvb3BiYWNrIFRlc3QgQ0EwIBcN\nMjYxMjI1MDIxNzAyWhgPMjA1NDA1MTIwMjE3MDJaMBQxEjAQBgNVBAMMCWxvY2Fs\naG9zdDCCASIwDQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBAK8ORLWge2pwHnsi\nlDygwytpZC84GwuauuW/iXceLX85aUgj7OvwcEuMOV8PlDAHg6f0a8OXwqW1WUTY\nOdrlhEUEDzUyU/sn6iSq+ohVdfTXx13wGndMKBAEqZPX/pi8rE9RXG0/a7MeK9/q\n9gVwBLIh7/HYGDgPCe19Gt5J4S6l5RyOo5grjbdW1ihtoY7EHTeuPOz3cNOb2zCn\nGYD7wJDYFkonx5aJzmA+/JZZVcshrVJhicxE3P3V8ICx+hkCl66jvldaOnES9F5I\nQSysGvhHXfQTOgybyzonMqTaQNZlb8zpdMSf5dbaMWLz/DJiMrX4tqEztanVHPfy\nPRkrKnsCAwEAAaNFMEMwCQYDVR0TBAIwADALBgNVHQ8EBAMCBaAwEwYDVR0lBAww\nCgYIKwYBBQUHAwEwFAYDVR0RBA0wC4IJbG9jYWxob3N0MA0GCSqGSIb3DQEBCwUA\nA4IBAQApnau0N0HYVOQpfXmJFdKuRUz6TU1x4s+rduv59kgPJnl+eMC9BEHZ2aOt\n1FI7whgrOb59bZt3X2q/CizvxAS7ZEjhOdlnKuTUA/cPIeGEtkvfrwGbHz2DLhq0\nFzPTTBmJlF9XZygrA9BNwxm2OdhJU2LJz/821zKOTlXy3M19T3/AWJcFXrS7aJsM\niijtrj1T8sQcRdUOOIg3qWOTlAyqgttjL6GDluFSVz0EbYQt2GNudzLjG7O8Qpiw\n7vGNWe+ofgoj7s40/KmjxupTpK31jC5BD/LVTyNx0XX0gFGcpe2EjkbycV4lTdkA\nB9uEVsfHx86iRuWIAkBDOrb9UF4G\n-----END CERTIFICATE-----\n"""
KEY_PEM = """-----BEGIN PRIVATE KEY-----\nMIIEvAIBADANBgkqhkiG9w0BAQEFAASCBKYwggSiAgEAAoIBAQCvDkS1oHtqcB57\nIpQ8oMMraWQvOBsLmrrlv4l3Hi1/OWlII+zr8HBLjDlfD5QwB4On9GvDl8KltVlE\n2Dna5YRFBA81MlP7J+okqvqIVXX018dd8Bp3TCgQBKmT1/6YvKxPUVxtP2uzHivf\n6vYFcASyIe/x2Bg4DwntfRreSeEupeUcjqOYK423VtYobaGOxB03rjzs93DTm9sw\npxmA+8CQ2BZKJ8eWic5gPvyWWVXLIa1SYYnMRNz91fCAsfoZApeuo75XWjpxEvRe\nSEEsrBr4R130EzoMm8s6JzKk2kDWZW/M6XTEn+XW2jFi8/wyYjK1+LahM7Wp1Rz3\n8j0ZKyp7AgMBAAECggEAEQPtMs2kDAmqNM7SI33UKqqRAIlOu6yGYSGNI4/CiAdq\nZTGKFw7lDhArCBiUD1e+TiYoZA0ixYegjdwJ7O3P6FjHf6S3hrCaW4ZmWWJxLOOH\nxJOQ3FVXNDi3y5/m5oK5qZtfcAZbmhVN2h3VBwdHNZIDPXnYiiO6vnj2vRznmeiA\nLxliUOqDz9n57GOelxPdXOKUwYqmm0EaWnat7tjeNM/ay5AejKxdunfopwfEN1mB\nt6s92PHuSDKGtk92boNOaRiMpXuwsAbO3xr43NlXTJ4YlyKnodIRXNI04KIZJ0Y0\nduMbzAsmQveX4ogsez/kjOBkl6hM8J+ZgE6kmR3o4QKBgQD14ogJBo2CnvHBi77z\nbNo+X3EjNqHGYINU6G7IVZQI8/MH0W3WBiFw+S0fGH6nW1+VeXwJRb+fJhnd9pv5\n9n+8/SCJ50WMMLnCqVA0x41WFeoQFrLDd+/pgb3ltUxqhFm1i36sXsqF88NGadgH\nKSOm3zGa0EgPJH/Yhr6+p+smmwKBgQC2QdHEfgNCZf+W+nwLhRkDOyDo+TXI3KBC\ndpu2EMMic0qt5eYO3nYo5deHR2Iwmvh/VgIMPGWsB/5zvue4xsfb5yhTKOOICbNU\n7Yn03aWvdZhPlxe7xVtmM83CyOvuVmltmegc7PxS7AYNRJeQ8HJ0y0sNNnHYb8Hx\nOYQL6VRZoQKBgErKEpKcOaLHccVrGjO0olVidmk9jstmQ8wpvriUvyhR+1QfcYct\n6jIQuJbCvpNtCY/PmdjALF7eGfQXtK29OnFjlOgdPlw73eTF1y2WnPjYRY+LN+iY\nrJKb8gTStmGXzCmaOnd3haZk1LqwKxNSghOZw97RB3oDohdcNNyM+suNAoGATQcQ\nUs03L27QUMzYdD3yTk1FIXGB67xi9vQN5yq6berwGwLY8lvO8IYDSyc+NnCoqZh+\nERHNnqFaRyzd3lgUy7msb0kOsMX4xuIFtjme9sLqdmjTHQbSFCW8xqAIJpjawfmU\nAfWexqT+AcmFjToyBW6N762c++5vtzWpuycIAUECgYA8gqqFkzZtuGod4F2U4VOd\nR0Lu7T34EQUmCokb18olC4DOr7fjC50Me7lnv21dcTXuqquKTwlKNkWqh1xNQgwC\nANfIRd6x8QRZxuuTxik+xP1tKMNaN+kO+3IgFxwFn3+JBnYgBYQDL/yLIu/H/xKt\nlDicqwZN524DvKKCstzWRQ==\n-----END PRIVATE KEY-----\n"""


CERT_FILE = ""
KEY_FILE = ""


def write_wav(seconds: float = 4.0) -> bytes:
    output = io.BytesIO()
    with wave.open(output, "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(8000)
        frames = bytearray()
        for index in range(int(8000 * seconds)):
            sample = int(6000 * math.sin(2 * math.pi * 440 * index / 8000))
            frames.extend(struct.pack("<h", sample))
        wav.writeframes(bytes(frames))
    return output.getvalue()


def icy_body(audio: bytes, title: str, metaint: int = 4096) -> bytes:
    text = f"StreamTitle='{title}';".encode()
    padded = b"\0" * (((len(text) + 15) // 16) * 16 - len(text))
    block = bytes([(len(text) + len(padded)) // 16]) + text + padded
    output = bytearray()
    for offset in range(0, len(audio), metaint):
        output.extend(audio[offset:offset + metaint])
        if offset + metaint < len(audio):
            output.extend(block)
    return bytes(output)


class RadioServer(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True
    address_family = socket.AF_INET

    def __init__(self, body: bytes, title: str, tls: bool = False):
        self.body = body
        self.title = title
        self.requests = 0
        self.lock = threading.Lock()
        self.context = None
        if tls:
            self.context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            self.context.load_cert_chain(CERT_FILE, KEY_FILE)
        super().__init__(("127.0.0.1", 0), RadioHandler)

    def get_request(self):
        sock, address = super().get_request()
        if self.context:
            sock = self.context.wrap_socket(sock, server_side=True)
        return sock, address


class RadioHandler(socketserver.BaseRequestHandler):
    def handle(self):
        data = bytearray()
        self.request.settimeout(5)
        while b"\r\n\r\n" not in data and len(data) < 65536:
            try:
                chunk = self.request.recv(4096)
            except OSError:
                return
            if not chunk:
                return
            data.extend(chunk)
        if not data.startswith(b"GET "):
            return
        server = self.server
        with server.lock:
            server.requests += 1
        headers = (
            "HTTP/1.1 200 OK\r\n"
            "icy-metaint: 4096\r\n"
            f"icy-name: {server.title}\r\n"
            "Content-Type: audio/mpeg\r\n"
            f"Content-Length: {len(server.body)}\r\n"
            "Connection: close\r\n\r\n"
        ).encode()
        try:
            self.request.sendall(headers + server.body)
        except OSError:
            pass


def find_launcher(stage: Path, explicit: str | None) -> Path:
    if explicit:
        path = Path(explicit)
        if not path.is_absolute():
            path = Path.cwd() / path
        return path
    for candidate in (
        stage / "AppRun",
        stage / "bin" / "xmms-launcher",
        stage / "usr" / "bin" / "xmms-classic",
    ):
        if os.access(candidate, os.X_OK):
            return candidate
    raise SystemExit(f"no executable launcher found under {stage}")


def player_env(stage: Path, work: Path) -> tuple[dict[str, str], Path]:
    home = work / "home"
    settings = home / ".xmms"
    temp = work / "tmp"
    runtime = work / "runtime"
    for directory in (settings, temp, runtime):
        directory.mkdir(parents=True, exist_ok=True)
    pcm = work / "pcm.raw"
    alsa = work / "alsa.conf"
    alsa.write_text(
        "pcm.!default {\n"
        " type file\n"
        f' file "{pcm}"\n'
        ' format "raw"\n'
        " slave.pcm {\n"
        "  type null\n"
        " }\n"
        "}\n"
        "ctl.!default {\n type null\n}\n",
        encoding="utf-8",
    )
    env = os.environ.copy()
    env.update({
        "HOME": str(home),
        "TMPDIR": str(temp),
        "XDG_RUNTIME_DIR": str(runtime),
        "XDG_CONFIG_HOME": str(work / "config"),
        "XMMS_USER_DIR": str(settings),
        "ALSA_CONFIG_PATH": str(alsa),
        "GSK_RENDERER": "cairo",
        "SNAP": str(stage),
        "SNAP_USER_COMMON": str(work / "common"),
        "SNAP_USER_DATA": str(work / "data"),
        "SNAP_REAL_HOME": str(work / "real"),
    })
    for name in ("common", "data", "real", "config"):
        (work / name).mkdir(parents=True, exist_ok=True)
    env.pop("WAYLAND_DISPLAY", None)
    env.pop("XMMS_PLUGIN_DIR", None)
    env.pop("XMMS_DATA_DIR", None)
    env.pop("XMMS_LOCALE_DIR", None)
    for candidate in (
        stage / "usr" / "lib" / "x86_64-linux-gnu" / "xmms",
        stage / "usr" / "lib" / "aarch64-linux-gnu" / "xmms",
        stage / "usr" / "lib" / "xmms",
    ):
        if candidate.is_dir():
            env["XMMS_PLUGIN_DIR"] = str(candidate)
            break
    if (stage / "usr" / "share" / "xmms").is_dir():
        env["XMMS_DATA_DIR"] = str(stage / "usr" / "share" / "xmms")
    if (stage / "usr" / "share" / "locale").is_dir():
        env["XMMS_LOCALE_DIR"] = str(stage / "usr" / "share" / "locale")
    libs = []
    for candidate in (
        stage / "usr" / "lib" / "x86_64-linux-gnu",
        stage / "usr" / "lib" / "aarch64-linux-gnu",
        stage / "usr" / "lib",
    ):
        if candidate.is_dir():
            libs.append(str(candidate))
    if env.get("LD_LIBRARY_PATH"):
        libs.append(env["LD_LIBRARY_PATH"])
    if libs:
        env["LD_LIBRARY_PATH"] = ":".join(libs)
    return env, pcm


def run_station(launcher: Path, env: dict[str, str], url: str,
                server: RadioServer, seconds: float,
                pcm: Path) -> tuple[bool, str]:
    command = [str(launcher), url]
    if not env.get("DISPLAY") and shutil.which("xvfb-run"):
        command = ["xvfb-run", "-a"] + command
    log = tempfile.TemporaryFile(mode="w+b")
    process = subprocess.Popen(command, env=env, stdout=log,
                               stderr=subprocess.STDOUT,
                               start_new_session=True)
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline and process.poll() is None:
        time.sleep(0.05)
    alive = process.poll() is None
    if alive:
        os.killpg(process.pid, signal.SIGTERM)
        try:
            process.wait(timeout=3)
        except subprocess.TimeoutExpired:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait(timeout=3)
    log.seek(0)
    output = log.read().decode("utf-8", errors="replace")
    log.close()
    if not alive:
        tail = "\n".join(output.splitlines()[-10:])
        return False, f"launcher exited before timeout\n{tail}"
    with server.lock:
        requests = server.requests
    if requests < 1:
        return False, "loopback station received no GET request"
    try:
        pcm_bytes = pcm.read_bytes()
    except OSError as exc:
        return False, f"decoded PCM output was not written: {exc}"
    if len(pcm_bytes) < 1024 or not any(pcm_bytes):
        return False, (
            f"station produced {len(pcm_bytes)} byte(s) of empty PCM output"
        )
    return True, (
        f"{requests} request(s), {len(pcm_bytes)} decoded PCM byte(s)"
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", type=Path)
    parser.add_argument("--launcher")
    parser.add_argument("--seconds", type=float, default=2.0)
    args = parser.parse_args()
    stage = args.stage.resolve()
    if not stage.is_dir():
        parser.error(f"stage directory not found: {stage}")
    launcher = find_launcher(stage, args.launcher)
    if not os.access(launcher, os.X_OK):
        parser.error(f"launcher not executable: {launcher}")
    if not os.environ.get("DISPLAY") and not shutil.which("xvfb-run"):
        print("staged-radio: SKIP no DISPLAY and xvfb-run unavailable")
        return 77
    global CERT_FILE, KEY_FILE
    audio = write_wav(max(4.0, args.seconds + 2.0))
    failures = 0
    with tempfile.TemporaryDirectory(prefix="xmms-staged-radio.") as tmp:
        work = Path(tmp)
        certfile = work / "server.crt"
        keyfile = work / "server.key"
        cafile = work / "ca.crt"
        certfile.write_text(CERT_PEM, encoding="utf-8")
        keyfile.write_text(KEY_PEM, encoding="utf-8")
        CERT_FILE = str(certfile)
        KEY_FILE = str(keyfile)
        cafile.write_text(CA_PEM, encoding="utf-8")
        for scheme in ("http", "https"):
            body = icy_body(audio, f"Staged {scheme.upper()} Radio")
            server = RadioServer(body, f"Staged {scheme.upper()} Radio",
                                 tls=scheme == "https")
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            host = "localhost" if scheme == "https" else "127.0.0.1"
            url = f"{scheme}://{host}:{server.server_address[1]}/radio"
            env, pcm = player_env(stage, work / scheme)
            if scheme == "https":
                env["SSL_CERT_FILE"] = str(cafile)
            ok, detail = run_station(launcher, env, url, server,
                                     args.seconds, pcm)
            server.shutdown()
            server.server_close()
            thread.join(timeout=5)
            if ok:
                print(f"ok - staged-radio/{scheme}: {detail}")
            else:
                failures += 1
                print(f"not ok - staged-radio/{scheme}: {detail}",
                      file=sys.stderr)
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
