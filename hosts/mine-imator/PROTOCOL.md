# Mine-imator bridge protocol (v1)

Mine-imator has no official plugin API. Tutorlume therefore talks to it through a **bridge**: a small piece of code inside
(or next to) Mine-imator that exposes its state and a few operations on a local socket. This file is the contract a
bridge must implement. Nothing here assumes a particular Mine-imator version or fork.

Requests must be **compact single-line JSON** (no spaces after `:` or `,`): Mine-imator's runtime parser ignores
requests written with spaces. Replies may be formatted freely.

Transport: TCP on `127.0.0.1` (never a public interface), one JSON object per line, UTF-8, `\n` terminated.
Every request carries an `id`; the reply echoes it. Replies must arrive within 5 s.

```
-> {"id":1,"op":"hello","protocol":1,"token":"<optional shared secret>"}
<- {"id":1,"ok":true,"app":"mine-imator","version":"2.1.0-pre","protocol":1}
```
After `hello` the bridge answers the same requests the core sends its host (see `tutorlume_tutorial.h`), plus the `id`:

| op | request fields | reply fields |
|---|---|---|
| `capabilities` | | `{"selection.read":"native", ...}` (omit what it cannot do) |
| `resolve` | `object:{name,objectType}` | `status` found / not_found / ambiguous, `handle`, `confidence` |
| `selection` | | `handle` ("" when nothing is selected) |
| `has_component` | `handle, component` | `result` |
| `get_property` | `handle, component, property` | `found, value` |
| `execute` | `action, args` | `ok, error` |

Mine-imator vocabulary used by the host:
- **object** = a timeline item, matched by its name; `objectType`: `character`, `block`, `item`, `camera`, `light`, `bone`, `any`.
- **component** = a timeline feature the item can have (`keyframes`, `shape`, `texture`).
- **property** = a timeline parameter (`position.x`, `rotation.y`, `scale.x`, `visible`, ...).
- **actions**: `editor.create_object` (add a timeline item), `editor.select_object`, `editor.set_property` (current value,
  not a keyframe), `editor.open_panel` (`timeline`, `properties`, `workspace`). Others answer `ok:false`.

Rules for a bridge: refuse everything without a valid `hello` when a token is configured; make each action one undo
step; never edit project files behind the user's back; report real capabilities only. The Tutorlume host never needs more
than the table above, so a bridge can be written in GML, a native extension, or an external process driving the app.

## File transport (for apps without sockets)
Same messages, exchanged through one shared directory: the client writes `request-<id>.tmp`, renames it to
`request-<id>.json`; the bridge answers by writing `response-<id>.tmp` and renaming it to `response-<id>.json`, and
deletes the request it consumed; the client deletes the response. Rename makes each file appear complete. The directory
must be user-private. Client timeout: 5 s per request.
