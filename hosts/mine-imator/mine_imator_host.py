#!/usr/bin/env python3
"""Ruvyxo Tutorial Engine - Mine-imator host: connects the C++ core to a Mine-imator bridge (see PROTOCOL.md).

    python mine_imator_host.py --tutorial first-timeline.tutorial.json --port 47700 [--token SECRET]

If the bridge is unreachable every capability is reported unsupported, so steps fall back to manual confirmation.
"""
from __future__ import annotations

import argparse
import json
import socket
import sys
import time
from pathlib import Path
from typing import Any, Optional

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "jasper"))
from jasper_host import Session, add_preference_arguments, open_session, run_terminal  # noqa: E402  (shared C ABI binding and terminal UI)


class TcpTransport:
    """One JSON object per line over a localhost socket (PROTOCOL.md, "TCP transport")."""

    def __init__(self, port: int, host: str = "127.0.0.1", timeout: float = 5.0):
        self.address, self.timeout = (host, port), timeout
        self._sock: Optional[socket.socket] = None
        self._file = None

    def open(self) -> None:
        self._sock = socket.create_connection(self.address, timeout=self.timeout)
        self._file = self._sock.makefile("rw", encoding="utf-8", newline="\n")

    def exchange(self, message: dict) -> dict:
        assert self._file is not None
        self._file.write(json.dumps(message) + "\n")
        self._file.flush()
        line = self._file.readline()
        if not line:
            raise OSError("bridge closed the connection")
        return json.loads(line)

    def is_open(self) -> bool:
        return self._file is not None

    def close(self) -> None:
        for closer in (self._file, self._sock):
            try:
                if closer:
                    closer.close()
            except OSError:
                pass
        self._file = self._sock = None


class FileTransport:
    """Request/response files in one directory (PROTOCOL.md, "File transport"): for apps without sockets."""

    def __init__(self, directory: str, timeout: float = 30.0, poll: float = 0.02):
        self.dir, self.timeout, self.poll = Path(directory), timeout, poll
        self._open = False

    def open(self) -> None:
        if not self.dir.is_dir():
            raise OSError(f"bridge directory not found: {self.dir}")
        self._open = True

    def exchange(self, message: dict) -> dict:
        response = self.dir / f"response-{message['id']}.json"
        temp, request = self.dir / f"request-{message['id']}.tmp", self.dir / f"request-{message['id']}.json"
        temp.write_text(json.dumps(message, separators=(",", ":")), encoding="utf-8")
        temp.replace(request)  # the bridge only ever sees complete files
        deadline = time.monotonic() + self.timeout
        while time.monotonic() < deadline:
            if response.exists():
                try:
                    reply = json.loads(response.read_text(encoding="utf-8"))
                except ValueError:
                    time.sleep(self.poll)  # still being written
                    continue
                response.unlink(missing_ok=True)
                return reply
            time.sleep(self.poll)
        request.unlink(missing_ok=True)
        raise OSError("bridge did not answer in time")

    def is_open(self) -> bool:
        return self._open

    def close(self) -> None:
        self._open = False


class BridgeAdapter:
    def __init__(self, port: int = 0, token: str = "", host: str = "127.0.0.1", timeout: float = 5.0, transport: Any = None):
        self.transport = transport or TcpTransport(port, host, timeout)
        self.token = token
        self._next = 1
        self.info: dict = {}

    def connect(self) -> bool:
        try:
            self.transport.open()
            hello = self._send({"op": "hello", "protocol": 1, **({"token": self.token} if self.token else {})})
            if not hello.get("ok") or hello.get("protocol") != 1:
                self.close()
                return False
            self.info = hello
            return True
        except (OSError, ValueError):
            self.close()
            return False

    def close(self) -> None:
        self.transport.close()

    def _send(self, message: dict) -> dict:
        message = {"id": self._next, **message}
        self._next += 1
        reply = self.transport.exchange(message)
        if reply.get("id") != message["id"]:
            raise ValueError("out-of-order reply")
        return reply

    def handle(self, request: dict) -> dict:
        op = request.get("op")
        if not self.transport.is_open():
            return {} if op == "capabilities" else {"ok": False, "error": "bridge not connected"} if op == "execute" else {"status": "unavailable"} if op == "resolve" else {}
        try:
            reply = self._send(request)
        except (OSError, ValueError) as error:
            self.close()
            return {"ok": False, "error": f"bridge error: {error}"} if op == "execute" else {}
        reply.pop("id", None)
        return reply


def main(argv: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="Run a Ruvyxo tutorial against a Mine-imator bridge.")
    parser.add_argument("--tutorial", required=True)
    parser.add_argument("--port", type=int, help="TCP port of the bridge")
    parser.add_argument("--dir", help="bridge directory (file transport) instead of a port")
    parser.add_argument("--token", default="")
    add_preference_arguments(parser)
    options = parser.parse_args(argv)
    if not options.port and not options.dir:
        parser.error("pass --port or --dir")
    adapter = BridgeAdapter(options.port or 0, options.token, transport=FileTransport(options.dir) if options.dir else None)
    if not adapter.connect():
        print("Could not reach the Mine-imator bridge; steps will need manual confirmation.")
    session = open_session(Path(options.tutorial), adapter, options)
    try:
        run_terminal(session, lambda q: session.ui.yes(input(q + " " + session.ui.get("terminalYesNo") + " ")))
    finally:
        session.close()
        adapter.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
