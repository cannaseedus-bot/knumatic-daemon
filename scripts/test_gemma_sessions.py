#!/usr/bin/env python3
"""
test_gemma_sessions.py — Feed session-replay.v1 records to a local model.

For each record:
  system  = r['bot_to_model']['system']   (KUHUL-mu system prompt)
  user    = facts_block + newline + question
  expected = r['bot_to_user']['final_response']

Scoring: checks whether key terms from the expected answer appear in the
model response (case-insensitive). Reports PASS / PARTIAL / FAIL per record.

Backends:
  --gguf PATH        Direct GGUF load via llama-cpp-python
  --endpoint URL     Any OpenAI-compatible /v1/chat/completions server
  --model NAME       Ollama model name (default: gemma3-1b-it:latest)

Usage:
  python scripts/test_gemma_sessions.py
      6 records (one per phase) via Ollama gemma3-1b-it:latest

  python scripts/test_gemma_sessions.py --gguf C:/Users/canna/.models/Qwen3-1.7B-Q8_0.gguf
      Load Qwen3-1.7B directly, run 6 phase records

  python scripts/test_gemma_sessions.py --gguf C:/Users/canna/.models/LFM2.5-1.2B-Instruct-Q8_0.gguf --all
      LFM 2.5 against all 30 records

  python scripts/test_gemma_sessions.py --endpoint http://127.0.0.1:9035 --model auto --all
      llama-server on 9035 (Advisor / Qwen3-4B), all records
"""
import argparse
import json
import re
import sys
import urllib.error
import urllib.request
from pathlib import Path

_ROOT    = Path(__file__).parent.parent
_SESSION = _ROOT / "kuhul-mu-sessions.jsonl"
_OLLAMA  = "http://127.0.0.1:11434"

# ── GGUF direct backend ───────────────────────────────────────────────────────

_llama_instance = None

def _gguf_chat(gguf_path: str, messages: list[dict], n_ctx: int = 4096) -> str:
    global _llama_instance
    if _llama_instance is None:
        from llama_cpp import Llama
        print(f"loading {Path(gguf_path).name} ...", flush=True)
        _llama_instance = Llama(
            model_path=gguf_path,
            n_ctx=n_ctx,
            n_threads=4,
            verbose=False,
        )
        print("model ready", flush=True)
    result = _llama_instance.create_chat_completion(
        messages=messages,
        temperature=0.0,
        max_tokens=1536,
        stop=["<|im_end|>", "<|endoftext|>"],
    )
    text = result["choices"][0]["message"]["content"].strip()
    # Strip Qwen3 thinking blocks if present
    text = re.sub(r"<think>.*?</think>", "", text, flags=re.DOTALL).strip()
    return text

# ── HTTP backend (Ollama or llama-server) ─────────────────────────────────────

def _http_chat(endpoint: str, model: str, messages: list[dict],
               timeout: int = 90, qwen: bool = False) -> str:
    payload: dict = {
        "model": model,
        "messages": messages,
        "stream": False,
        "temperature": 0.0,
        "max_tokens": 1536,
    }
    if qwen:
        payload["chat_template_kwargs"] = {"enable_thinking": False}
        payload["reasoning_effort"] = "none"

    # Try OpenAI-compat path first, then Ollama native
    for path, extract in [
        ("/v1/chat/completions",
         lambda d: d["choices"][0]["message"]["content"]),
        ("/api/chat",
         lambda d: d["message"]["content"]),
    ]:
        data = json.dumps(payload).encode()
        req  = urllib.request.Request(
            f"{endpoint}{path}",
            data=data,
            headers={"Content-Type": "application/json"},
            method="POST",
        )
        try:
            with urllib.request.urlopen(req, timeout=timeout) as resp:
                body = json.loads(resp.read())
                text = extract(body).strip()
                # Strip Qwen3 thinking blocks
                text = re.sub(r"<think>.*?</think>", "", text, flags=re.DOTALL).strip()
                return text
        except urllib.error.HTTPError as e:
            if e.code in (404, 405):
                continue
            raise
    raise RuntimeError(f"No working chat endpoint at {endpoint}")

# ── Scoring ───────────────────────────────────────────────────────────────────

def _key_terms(text: str) -> list[str]:
    tokens = re.findall(r'[A-Za-z0-9]+', text)
    skip   = {"the", "and", "for", "are", "is", "it", "in", "of", "to",
               "a", "an", "at", "by", "be", "as", "or", "its", "so"}
    return [t.lower() for t in tokens if len(t) >= 3 and t.lower() not in skip]

def _score(expected: str, actual: str) -> tuple[str, int, int]:
    exp_terms = set(_key_terms(expected))
    act_lower  = actual.lower()
    matched    = sum(1 for t in exp_terms if t in act_lower)
    total      = len(exp_terms)
    if total == 0:
        return "skip", 0, 0
    ratio   = matched / total
    verdict = "PASS" if ratio >= 0.60 else ("PARTIAL" if ratio >= 0.35 else "FAIL")
    return verdict, matched, total

# ── Sampling ──────────────────────────────────────────────────────────────────

def _pick_one_per_phase(records: list[dict]) -> list[dict]:
    phase_order = ["@Pop", "@Wo", "@Yax", "@Sek", "@Chen", "@Xul"]
    by_phase: dict[str, list[dict]] = {p: [] for p in phase_order}
    for r in records:
        by_phase.setdefault(r["validation"]["phase_routed"], []).append(r)
    return [by_phase[p][0] for p in phase_order if by_phase.get(p)]

# ── Entry point ───────────────────────────────────────────────────────────────

def main() -> None:
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")

    ap = argparse.ArgumentParser(
        description="Test a local model against kuhul-mu session Q&A pairs"
    )
    ap.add_argument("--gguf",     default=None,
                    help="Path to a GGUF file (loads via llama-cpp-python)")
    ap.add_argument("--endpoint", default=None,
                    help="OpenAI-compat endpoint, e.g. http://127.0.0.1:9035")
    ap.add_argument("--model",    default="gemma3-1b-it:latest",
                    help="Model name for Ollama / llama-server (default: gemma3-1b-it:latest)")
    ap.add_argument("--qwen",     action="store_true",
                    help="Send Qwen3 thinking-disable params to the server")
    ap.add_argument("--session",  default=str(_SESSION))
    ap.add_argument("--all",      action="store_true", help="Run all 30 records")
    ap.add_argument("--id",       default=None,  help="Run one record by ID")
    ap.add_argument("--timeout",  type=int, default=90)
    ap.add_argument("--n-ctx",    type=int, default=4096,
                    help="Context length for GGUF backend (default 4096)")
    args = ap.parse_args()

    with open(args.session, encoding="utf-8") as f:
        all_records = [json.loads(l) for l in f if l.strip()]

    if args.id:
        records = [r for r in all_records if r["id"] == args.id]
        if not records:
            print(f"ERROR: id {args.id!r} not found", file=sys.stderr)
            sys.exit(1)
    elif args.all:
        records = all_records
    else:
        records = _pick_one_per_phase(all_records)

    # Determine backend label
    if args.gguf:
        backend_label = Path(args.gguf).name
        # auto-detect Qwen
        if not args.qwen and "qwen" in args.gguf.lower():
            args.qwen = True
    elif args.endpoint:
        backend_label = f"{args.endpoint}  model={args.model}"
    else:
        backend_label = f"ollama:{args.model}"

    print(f"backend : {backend_label}")
    print(f"records : {len(records)}")
    print("-" * 72)

    results: dict[str, int] = {"PASS": 0, "PARTIAL": 0, "FAIL": 0}

    for r in records:
        rid      = r["id"]
        phase    = r["validation"]["phase_routed"]
        system   = r["bot_to_model"]["system"]
        fb_raw   = r["bot_to_model"]["facts_block"]
        question = r["bot_to_model"]["question"]
        expected = r["bot_to_user"]["final_response"]
        # Strip gram-term routing lines — model only needs the fact content
        fb = "\n".join(
            l for l in fb_raw.splitlines()
            if not re.match(r'^(unigram|bigram|trigram):', l.strip())
        )
        user_msg = f"{fb}\n\n{question}"
        messages = [
            {"role": "system", "content": system},
            {"role": "user",   "content": user_msg},
        ]

        print(f"\n[{rid}]  {phase}")
        print(f"Q: {question}")
        print(f"E: {expected}")

        try:
            if args.gguf:
                actual = _gguf_chat(args.gguf, messages, n_ctx=args.n_ctx)
            elif args.endpoint:
                actual = _http_chat(args.endpoint, args.model, messages,
                                    timeout=args.timeout, qwen=args.qwen)
            else:
                actual = _http_chat(_OLLAMA, args.model, messages,
                                    timeout=args.timeout)
        except Exception as exc:
            print(f"ERROR: {exc}")
            results["FAIL"] += 1
            continue

        print(f"A: {actual}")
        verdict, matched, total = _score(expected, actual)
        results[verdict] = results.get(verdict, 0) + 1
        print(f"   -> {verdict}  ({matched}/{total} key terms)")

    total_run = sum(results.values())
    print("\n" + "-" * 72)
    print(f"PASS={results['PASS']}  PARTIAL={results['PARTIAL']}  FAIL={results['FAIL']}")
    if total_run:
        pct = (results["PASS"] + results["PARTIAL"] * 0.5) / total_run * 100
        print(f"score: {pct:.0f}%  ({total_run} records)")

if __name__ == "__main__":
    main()
