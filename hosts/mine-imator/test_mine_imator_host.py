"""Runs first-timeline through the real C core against a FAKE bridge, then with the bridge down.
TUTORLUME_TUTORIAL_LIB=<dll> python -I hosts/mine-imator/test_mine_imator_host.py"""
import socket
import sys
from pathlib import Path

here = Path(__file__).resolve().parent
sys.path.insert(0, str(here))
import tempfile  # noqa: E402
from fake_bridge import FakeBridge, FakeFileBridge  # noqa: E402
from mine_imator_host import BridgeAdapter, FileTransport, Session  # noqa: E402

text = (here / "first-timeline.tutorial.json").read_text(encoding="utf-8")


def drive(session):
    session.start()
    session.tick()
    for _ in range(30):
        if session.snapshot()["session"] != "running":
            break
        outcome = session.do_it()
        if outcome == "needs_confirmation":
            outcome = session.confirm_action(True)
        session.tick()
        if outcome in ("unsupported", "failed"):
            session.confirm_step()
            session.tick()
    return session.snapshot()["session"]


# 1) bridge up: the tutorial completes and the app state matches
bridge = FakeBridge()
adapter = BridgeAdapter(bridge.port)
assert adapter.connect() and adapter.info["app"] == "mine-imator"
session = Session(text, adapter)
assert drive(session) == "completed", session.snapshot()
item = next(iter(bridge.items.values()))
assert item["name"] == "Steve" and item["properties"]["position.x"] == 5 and bridge.selected
session.close(); adapter.close(); bridge.stop()

# 2) wrong token: connection is refused, nothing is executed
secured = FakeBridge(token="s3cret")
assert not BridgeAdapter(secured.port, token="nope").connect()
assert BridgeAdapter(secured.port, token="s3cret").connect()
secured.stop()

# 3) bridge down: every capability is unsupported, so the user confirms each step by hand
probe = socket.socket(); probe.bind(("127.0.0.1", 0)); dead_port = probe.getsockname()[1]; probe.close()
offline = BridgeAdapter(dead_port, timeout=0.5)
assert not offline.connect()
session = Session(text, offline)
assert drive(session) == "completed"  # manual fallback: do_it is unsupported/failed, confirm moves on
session.close()
# 4) file transport: same tutorial, same result, through request/response files
with tempfile.TemporaryDirectory() as folder:
    files = FakeFileBridge(folder)
    adapter = BridgeAdapter(transport=FileTransport(folder))
    assert adapter.connect()
    session = Session(text, adapter)
    assert drive(session) == "completed", session.snapshot()
    assert next(iter(files.items.values()))["properties"]["position.x"] == 5
    session.close(); adapter.close(); files.stop()
    assert not BridgeAdapter(transport=FileTransport(folder + "-missing")).connect()
print("mine-imator host: ok")
