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
from pathlib import Path
from typing import Any, Optional

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "jasper"))
from jasper_host import Session, run_terminal  # noqa: E402  (shared C ABI binding and terminal UI)


class BridgeAdapter:
    def __init__(self, port: int, token: str = "", host: str = "127.0.0.1", timeout: float = 5.0):
        self.address, self.token, self.timeout = (host, port), token, timeout
        self._sock: Optional[socket.socket] = None
        self._file = None
        self._next = 1
        self.info: dict = {}

    def connect(self) -> bool:
        try:
            self._sock = socket.create_connection(self.address, timeout=self.timeout)
            self._file = self._sock.makefile("rw", encoding="utf-8", newline="\n")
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
        for closer in (self._file, self._sock):
            try:
                if closer:
                    closer.close()
            except OSError:
                pass
        self._file = self._sock = None

    def _send(self, message: dict) -> dict:
        message = {"id": self._next, **message}
        self._next += 1
        assert self._file is not None
        self._file.write(json.dumps(message) + "\n")
        self._file.flush()
        line = self._file.readline()
        if not line:
            raise OSError("bridge closed the connection")
        reply = json.loads(line)
        if reply.get("id") != message["id"]:
            raise ValueError("out-of-order reply")
        return reply

    def handle(self, request: dict) -> dict:
        op = request.get("op")
        if self._file is None:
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
    parser.add_argument("--port", type=int, required=True)
    parser.add_argument("--token", default="")
    options = parser.parse_args(argv)
    adapter = BridgeAdapter(options.port, options.token)
    if not adapter.connect():
        print("Could not reach the Mine-imator bridge; steps will need manual confirmation.")
    session = Session(Path(options.tutorial).read_text(encoding="utf-8"), adapter)
    try:
        run_terminal(session, lambda q: input(q + " [y/N] ").strip().lower() == "y")
    finally:
        session.close()
        adapter.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
