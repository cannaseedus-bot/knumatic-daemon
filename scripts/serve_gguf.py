#!/usr/bin/env python3
"""
serve_gguf.py — Lightweight llama-cpp-python server: model loads idle, waits for requests.

Loads the GGUF model at startup (idle, no inference) and exposes
/v1/chat/completions on a local port. If a .sidecar.json is found alongside
the GGUF (or supplied via --sidecar), the sidecar persona is prepended to the
system prompt and relevant knowledge_facts are injected based on keyword overlap
with the user message.

Usage:
  python scripts/serve_gguf.py --gguf C:/Users/canna/.models/Qwen3-1.7B-Q8_0.gguf
      Serve on :9035 (default advisor port)

  python scripts/serve_gguf.py --gguf C:/Users/canna/.models/Qwen3-4B-Q8_0.gguf --port 9035

  python scripts/serve_gguf.py --gguf C:/Users/canna/.models/LFM2.5-1.2B-Instruct-Q8_0.gguf --port 9036

Stop: Ctrl-C
"""
import argparse
import json
import re
import sys
import time
import traceback
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from threading import Lock

# ── Model state ───────────────────────────────────────────────────────────────

_lock  = Lock()
_llm   = None
_model_name = ""
_sidecar: dict | None = None
_top_k_facts: int = 5

def _load_model(gguf_path: str, n_ctx: int, n_threads: int, n_gpu_layers: int) -> None:
    global _llm, _model_name
    from llama_cpp import Llama
    print(f"[serve_gguf] loading {Path(gguf_path).name} ...", flush=True)
    t0 = time.time()
    _llm = Llama(
        model_path=gguf_path,
        n_ctx=n_ctx,
        n_threads=n_threads,
        n_gpu_layers=n_gpu_layers,
        verbose=False,
    )
    _model_name = Path(gguf_path).stem
    print(f"[serve_gguf] model ready  ({time.time()-t0:.1f}s)  idle on port", flush=True)

def _load_sidecar(gguf_path: str, sidecar_path: str | None) -> None:
    global _sidecar
    candidate = Path(sidecar_path) if sidecar_path else Path(gguf_path + ".sidecar.json")
    if candidate.exists():
        _sidecar = json.loads(candidate.read_text(encoding="utf-8"))
        print(f"[serve_gguf] sidecar loaded  id={_sidecar.get('id','?')}", flush=True)
    else:
        print("[serve_gguf] no sidecar — raw completions only", flush=True)

# ── Sidecar injection ─────────────────────────────────────────────────────────

def _inject_sidecar(messages: list[dict], top_k: int | None = None) -> list[dict]:
    top_k = _top_k_facts if top_k is None else top_k
    if not _sidecar:
        return messages
    adapter = _sidecar.get("adapter", {})
    persona  = adapter.get("micronaut.agent.persona", "")
    sys_base = adapter.get("micronaut.agent.system_prompt", "")
    kfacts   = adapter.get("knowledge_facts") or []

    # Keyword match — score each fact against combined user messages
    user_text = " ".join(
        m["content"].lower()
        for m in messages if m.get("role") == "user"
    )
    user_tokens = set(re.findall(r'[a-z0-9]+', user_text))

    scored = []
    for kf in kfacts:
        kws   = set(kf.get("keywords") or [])
        score = len(kws & user_tokens)
        if score > 0:
            scored.append((score, kf.get("fact_line", "")))
    scored.sort(key=lambda x: x[0], reverse=True)
    selected_facts = [fl for _, fl in scored[:top_k]]

    injected_prefix = persona
    if selected_facts:
        injected_prefix += "\n\n" + "\n".join(selected_facts)
    elif sys_base:
        injected_prefix += "\n\n" + sys_base[:2000]

    # Prepend to existing system message or insert new one
    out = list(messages)
    if out and out[0].get("role") == "system":
        out[0] = {**out[0], "content": injected_prefix + "\n\n" + out[0]["content"]}
    else:
        out.insert(0, {"role": "system", "content": injected_prefix})
    return out

# ── HTTP handler ──────────────────────────────────────────────────────────────

class _Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass  # silence access log

    def _send_json(self, code: int, body: dict) -> None:
        data = json.dumps(body, ensure_ascii=False).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path == "/health":
            self._send_json(200, {"ok": True, "status": "ok", "model": _model_name})
        elif self.path in ("/v1/models", "/api/tags"):
            self._send_json(200, {"data": [{"id": _model_name}]})
        else:
            self._send_json(404, {"error": "route not found"})

    def do_POST(self):
        if self.path not in ("/v1/chat/completions",):
            self._send_json(404, {"error": "route not found"})
            return
        length = int(self.headers.get("Content-Length", 0))
        try:
            body   = json.loads(self.rfile.read(length))
        except json.JSONDecodeError:
            self._send_json(400, {"error": "invalid JSON"})
            return

        messages    = body.get("messages", [])
        temperature = float(body.get("temperature", 0.0))
        max_tokens  = int(body.get("max_tokens", 1536))

        messages = _inject_sidecar(messages)

        t0 = time.time()
        with _lock:
            try:
                result = _llm.create_chat_completion(
                    messages=messages,
                    temperature=temperature,
                    max_tokens=max_tokens,
                    stop=["<|im_end|>", "<|endoftext|>", "<|eot_id|>"],
                )
            except Exception as exc:
                traceback.print_exc()
                self._send_json(500, {"error": str(exc)})
                return

        content  = result["choices"][0]["message"]["content"].strip()
        content  = re.sub(r"<think>.*?</think>", "", content, flags=re.DOTALL).strip()
        elapsed  = int((time.time() - t0) * 1000)

        response = {
            "id": f"gguf-{int(time.time()*1000)}",
            "object": "chat.completion",
            "model": _model_name,
            "choices": [{
                "index": 0,
                "message": {"role": "assistant", "content": content},
                "finish_reason": result["choices"][0].get("finish_reason", "stop"),
            }],
            "usage": result.get("usage", {}),
            "elapsed_ms": elapsed,
        }
        self._send_json(200, response)

# ── Entry point ───────────────────────────────────────────────────────────────

def main() -> None:
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")

    ap = argparse.ArgumentParser(description="Idle llama-cpp-python HTTP server for a GGUF model")
    ap.add_argument("--gguf",         required=True, help="Path to GGUF model file")
    ap.add_argument("--sidecar",      default=None,  help="Path to .sidecar.json (default: <gguf>.sidecar.json)")
    ap.add_argument("--port",         type=int, default=9035)
    ap.add_argument("--host",         default="127.0.0.1")
    ap.add_argument("--n-ctx",        type=int, default=4096)
    ap.add_argument("--n-threads",    type=int, default=4)
    ap.add_argument("--n-gpu-layers", type=int, default=0,
                    help="Layers to offload to GPU via CUDA/Metal/DirectML (default 0=CPU)")
    ap.add_argument("--top-k-facts",  type=int, default=5,
                    help="Max sidecar facts to inject per request (default 5)")
    args = ap.parse_args()

    global _top_k_facts
    _top_k_facts = args.top_k_facts

    _load_sidecar(args.gguf, args.sidecar)
    _load_model(args.gguf, args.n_ctx, args.n_threads, args.n_gpu_layers)

    server = HTTPServer((args.host, args.port), _Handler)
    print(f"[serve_gguf] listening on http://{args.host}:{args.port}  (idle)", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\n[serve_gguf] shutdown", flush=True)

if __name__ == "__main__":
    main()
