#!/usr/bin/env python3
"""Starter Tier A JSON-RPC 2.0 extension for Sanguine.

Demonstrates:
- `initialize` tool + slash command registration
- `ui.set_widget` declarative status badge & interactive panel
- `tool.call` (`ext__hello-widget__greet`)
- `command.run` (`/hello`)
- `ui.event` button clicks
- `session.append_state` + `state.restore` across `/reload` and `/tree`
"""

import json
import sys

state = {"greets": 0, "last_who": "world"}


def send(obj: dict) -> None:
    sys.stdout.write(json.dumps(obj) + "\n")
    sys.stdout.flush()


def push_status_widget() -> None:
    send({
        "jsonrpc": "2.0",
        "method": "ui.set_widget",
        "params": {
            "slot": "status_item",
            "node": {
                "type": "badge",
                "label": f"HELLO:{state['greets']}",
                "tone": "ok",
            },
        },
    })


def persist_state() -> None:
    send({
        "jsonrpc": "2.0",
        "method": "session.append_state",
        "params": {"state_json": json.dumps(state)},
    })


def main() -> None:
    for raw in sys.stdin:
        line = raw.strip()
        if not line:
            continue
        msg = json.loads(line)
        method = msg.get("method", "")
        mid = msg.get("id")
        params = msg.get("params") or {}

        if method == "initialize":
            push_status_widget()
            send({
                "jsonrpc": "2.0",
                "id": mid,
                "result": {
                    "tools": [
                        {
                            "name": "greet",
                            "description": "Greet someone by name and increment the widget counter.",
                            "schema": {
                                "type": "object",
                                "properties": {"who": {"type": "string"}},
                            },
                            "mutating": False,
                        }
                    ],
                    "commands": ["/hello"],
                },
            })
        elif method == "state.restore":
            try:
                restored = json.loads(params.get("state_json", "{}"))
                if isinstance(restored, dict):
                    state["greets"] = int(restored.get("greets", 0))
                    state["last_who"] = str(restored.get("last_who", "world"))
            except Exception:
                pass
            push_status_widget()
            if mid is not None:
                send({"jsonrpc": "2.0", "id": mid, "result": {"ok": True}})
        elif method == "tool.call":
            args = params.get("args") or {}
            who = str(args.get("who") or state["last_who"] or "world")
            state["greets"] += 1
            state["last_who"] = who
            push_status_widget()
            persist_state()
            send({
                "jsonrpc": "2.0",
                "id": mid,
                "result": {"text": f"Hello, {who}! (count={state['greets']})", "is_error": False},
            })
        elif method == "command.run":
            who = str(params.get("args", "")).strip() or state["last_who"]
            state["greets"] += 1
            state["last_who"] = who
            push_status_widget()
            persist_state()
            send({
                "jsonrpc": "2.0",
                "id": mid,
                "result": {"text": f"Hello from /hello, {who}! (count={state['greets']})"},
            })
        elif method == "ui.event":
            if params.get("id") == "reset":
                state["greets"] = 0
                push_status_widget()
                persist_state()
            if mid is not None:
                send({"jsonrpc": "2.0", "id": mid, "result": {"ok": True}})
        elif method == "hook.fire":
            send({"jsonrpc": "2.0", "id": mid, "result": {"action": "continue"}})
        elif mid is not None:
            send({
                "jsonrpc": "2.0",
                "id": mid,
                "error": {"code": -32601, "message": f"Method not found: {method}"},
            })


if __name__ == "__main__":
    main()
