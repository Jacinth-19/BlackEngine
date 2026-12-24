#!/usr/bin/env python3
"""Mock local-model server for AI-assistant tests (Ollama + OpenAI-compatible).

Speaks just enough of POST /api/chat and POST /v1/chat/completions for
`blackplayer --aiping` and the editor copilot to round-trip without a real
model. Replies MOCK_OK, or a create_entity tool block when the user message
mentions adding a crate (handy for trying the editor's Apply flow).

Usage: python3 tools/mock_ai.py [port=11499]
"""
import json
import sys
from http.server import BaseHTTPRequestHandler, HTTPServer


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_POST(self):
        n = int(self.headers.get("Content-Length", "0") or 0)
        try:
            req = json.loads(self.rfile.read(n).decode("utf-8", "replace"))
        except Exception:
            req = {}
        user = ""
        for m in req.get("messages", []):
            if m.get("role") == "user":
                user = m.get("content", "")
        if "crate" in user.lower():
            content = ("I'll add that crate for you.\n```json\n"
                       "{\"tool\":\"create_entity\",\"kind\":\"crate\"}\n```")
        else:
            content = "MOCK_OK"
        if self.path.endswith("/api/chat"):
            payload = {"model": req.get("model", "mock"),
                       "message": {"role": "assistant", "content": content}, "done": True}
        else:
            payload = {"id": "mock", "object": "chat.completion",
                       "choices": [{"index": 0, "message": {"role": "assistant", "content": content},
                                    "finish_reason": "stop"}]}
        body = json.dumps(payload).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 11499
    print(f"mock ai listening on 127.0.0.1:{port}", flush=True)
    HTTPServer(("127.0.0.1", port), Handler).serve_forever()
