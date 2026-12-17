"""A simulated Mine-imator bridge implementing PROTOCOL.md, for tests. It is NOT Mine-imator."""
import json
import socketserver
import threading


class FakeBridge:
    def __init__(self, token: str = ""):
        self.items, self.selected, self.token, self.next_id = {}, None, token, 1
        self.log = []
        outer = self

        class Handler(socketserver.StreamRequestHandler):
            def handle(self):
                authed = not outer.token
                for raw in self.rfile:
                    request = json.loads(raw)
                    reply = {"id": request["id"]}
                    op = request.get("op")
                    if op == "hello":
                        authed = authed or request.get("token") == outer.token
                        reply.update({"ok": authed, "app": "mine-imator", "version": "fake", "protocol": 1})
                    elif not authed:
                        reply.update({"ok": False, "error": "unauthorized"})
                    else:
                        outer.log.append(op)
                        reply.update(outer.answer(request))
                    self.wfile.write((json.dumps(reply) + "\n").encode())

        self.server = socketserver.ThreadingTCPServer(("127.0.0.1", 0), Handler)
        self.server.daemon_threads = True
        self.port = self.server.server_address[1]
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def stop(self):
        self.server.shutdown()
        self.server.server_close()

    def find(self, ref):
        kind = ref.get("objectType", "")
        return [h for h, i in self.items.items() if i["name"] == ref["name"] and kind in ("", "any", i["type"])]

    def answer(self, r):
        op = r["op"]
        if op == "capabilities":
            return {k: "native" for k in ("selection.read", "objects.inspect", "actions.execute", "events.subscribe")}
        if op == "resolve":
            found = self.find(r["object"])
            if not found:
                return {"status": "not_found"}
            return {"status": "found", "handle": found[0], "confidence": 1} if len(found) == 1 else {"status": "ambiguous"}
        if op == "selection":
            return {"handle": self.selected or ""}
        if op == "has_component":
            return {"result": r["component"] in self.items[r["handle"]]["components"]}
        if op == "get_property":
            props = self.items[r["handle"]]["properties"]
            return {"found": r["property"] in props, "value": props.get(r["property"])}
        if op == "execute":
            a, args = r["action"], r.get("args", {})
            if a == "editor.create_object":
                handle = f"t{self.next_id}"
                self.next_id += 1
                self.items[handle] = {"name": args["name"], "type": args.get("objectType", "character"), "components": ["keyframes"], "properties": {"position.x": 0}}
                return {"ok": True, "error": ""}
            if a in ("editor.select_object", "editor.set_property"):
                found = self.find(args["object"])
                if len(found) != 1:
                    return {"ok": False, "error": "object not found or ambiguous"}
                if a == "editor.select_object":
                    self.selected = found[0]
                else:
                    self.items[found[0]]["properties"][args["property"]] = args["value"]
                return {"ok": True, "error": ""}
            if a == "editor.open_panel":
                return {"ok": True, "error": ""}
            return {"ok": False, "error": f"{a} is not supported"}
        return {}
