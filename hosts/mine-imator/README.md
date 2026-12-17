# Mine-imator host (bridge client)

Mine-imator has no official plugin API, so this host does not touch the app directly. It speaks the small
[bridge protocol](PROTOCOL.md) to whatever bridge is running next to Mine-imator (an extension, a fork, or an external
process), and drives the C++ core through the C ABI.

```
python mine_imator_host.py --tutorial first-timeline.tutorial.json --port 47700 [--token SECRET]
python mine_imator_host.py --tutorial first-timeline.tutorial.json --dir <bridge directory>   # file transport
```
Set `RUVYXO_TUTORIAL_LIB` to the core DLL if it is not under `build/`.

## Status
See [FEASIBILITY.md](FEASIBILITY.md): the official source has no plugin API and no sockets, so a file-based bridge inside a patched Mine-imator is the realistic route.

- **Tested only against a simulated bridge** (`fake_bridge.py`): tutorial completes, state matches, a wrong token is
  refused, and with the bridge down every step falls back to manual confirmation. Both transports (TCP and files) are tested.
- **No real Mine-imator bridge exists in this repository**, and no Mine-imator version was run or downloaded. The
  protocol is a proposal; whether Mine-imator (2.1 is pre-release) or the community "Mine-imator Extended" MCP bridge can
  implement it is the open feasibility question. Per the plan, that probe comes before any claim of support.
- The mapping of timelines, panels and properties in PROTOCOL.md is untested against the real application.

Test: `RUVYXO_TUTORIAL_LIB=<dll> python -I hosts/mine-imator/test_mine_imator_host.py`
