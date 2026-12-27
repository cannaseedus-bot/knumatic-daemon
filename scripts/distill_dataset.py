#!/usr/bin/env python3
"""
distill_dataset.py — Distill a dataset into JsonML @category AIML rules via Gemma/Qwen.

Reads a dataset file (CSV or JSONL), sends each row to a local Ollama model, and
generates a JsonML @category rule per row. Captures Qwen <think>...</think> blocks
as @think metadata for field gravity analysis.

Usage:
    python scripts/distill_dataset.py --dataset data.jsonl --out distilled.jsonl
    python scripts/distill_dataset.py --dataset data.csv --model qwen2.5:1.5b --out distilled.jsonl
    python scripts/distill_dataset.py --dataset data.jsonl --dry-run

Dataset JSONL format (one JSON object per line):
    {"question": "...", "answer": "...", "thinking": "...", "domain": "workflow"}

Dataset CSV format:
    question,answer,thinking,domain

Output: JsonML @category JSONL, loadable by jsonml_to_corpus.py

Env vars:
    MICRONAUT_JML_HOST   Ollama host (default: localhost)
    MICRONAUT_JML_PORT   Ollama port (default: 17882)
    MICRONAUT_JML_MODEL  Ollama model (default: gemma2:2b)
"""
import argparse, csv, json, os, re, sys, time
from pathlib import Path
import urllib.request, urllib.error

OLLAMA_HOST  = os.getenv("MICRONAUT_JML_HOST",  "localhost")
OLLAMA_PORT  = int(os.getenv("MICRONAUT_JML_PORT", "17882"))
OLLAMA_MODEL = os.getenv("MICRONAUT_JML_MODEL",  "gemma2:2b")

DISTILL_SYSTEM_PROMPT = """\
You are a KNUMATIC workflow grammar generator. Given a question/answer pair from a dataset,
output exactly one line of valid JSON representing a JsonML @category AIML rule.

Output format (one JSON object):
{"@category":{"@pattern":"UPPERCASE PATTERN WITH WILDCARDS *","@template":["response text with star refs like ","{\\"@star\\":\\"1\\"}"]}}

Rules:
- Pattern must be uppercase and use * for variable parts
- Template is a JSON array of strings and {"@star":"N"} objects
- One rule per input, no explanation, no markdown
- If the answer involves reasoning/thinking, wrap the prompt in {"@think":"...","@name":"distill"}
- Domain: knumatic workflow (agents, skills, workflows, bots, grammar, canvas, JsonML)
"""

def ollama_generate(prompt: str, model: str = OLLAMA_MODEL, host: str = OLLAMA_HOST,
                    port: int = OLLAMA_PORT) -> tuple[str, str]:
    """
    Call Ollama /api/generate. Returns (think_content, response_text).
    think_content is the content of <think>...</think> from Qwen models.
    """
    url = f"http://{host}:{port}/api/generate"
    body = json.dumps({
        "model": model,
        "prompt": prompt,
        "stream": False,
        "keep_alive": 0,
        "options": {"temperature": 0.3, "top_p": 0.9},
    }).encode()
    req = urllib.request.Request(url, data=body, method="POST",
                                 headers={"Content-Type": "application/json"})
    try:
        with urllib.request.urlopen(req, timeout=60) as resp:
            data = json.loads(resp.read())
            raw = data.get("response", "")
    except urllib.error.URLError as e:
        raise RuntimeError(f"Ollama unavailable at {url}: {e}") from e

    # Extract <think>...</think> block (Qwen chain-of-thought)
    think = ""
    m = re.search(r"<think>(.*?)</think>", raw, re.DOTALL)
    if m:
        think = m.group(1).strip()
        raw = raw[:m.start()] + raw[m.end():]
    return think.strip(), raw.strip()


def row_to_prompt(row: dict) -> str:
    q = row.get("question", row.get("input", "")).strip()
    a = row.get("answer",   row.get("output", "")).strip()
    t = row.get("thinking", "").strip()
    domain = row.get("domain", "workflow").strip()
    parts = [f"Question: {q}"] if q else []
    if t: parts.append(f"Thinking: {t}")
    if a: parts.append(f"Answer: {a}")
    parts.append(f"Domain: {domain}")
    return "\n".join(parts)


def parse_category_from_response(text: str) -> dict | None:
    """Find the first valid @category JSON object in the LLM response."""
    # Try the whole text first
    text = text.strip()
    # Remove markdown code fences
    text = re.sub(r"^```(?:json)?\s*", "", text, flags=re.MULTILINE)
    text = re.sub(r"```\s*$", "", text, flags=re.MULTILINE)
    text = text.strip()

    # Try parsing each line as JSON
    for line in text.splitlines():
        line = line.strip()
        if not line or not line.startswith("{"):
            continue
        try:
            obj = json.loads(line)
            if "@category" in obj and isinstance(obj["@category"], dict):
                cat = obj["@category"]
                if "@pattern" in cat and "@template" in cat:
                    return obj
        except json.JSONDecodeError:
            continue

    # Try parsing the full response
    try:
        obj = json.loads(text)
        if "@category" in obj:
            return obj
    except json.JSONDecodeError:
        pass

    return None


def read_dataset(path: str) -> list[dict]:
    rows = []
    p = Path(path)
    if p.suffix.lower() == ".csv":
        with open(p, encoding="utf-8", newline="") as f:
            reader = csv.DictReader(f)
            rows = list(reader)
    else:
        # JSONL
        with open(p, encoding="utf-8") as f:
            for line in f:
                line = line.strip()
                if not line or line.startswith("#"):
                    continue
                try:
                    obj = json.loads(line)
                    if isinstance(obj, dict):
                        rows.append(obj)
                except json.JSONDecodeError as e:
                    print(f"  Warning: skipping malformed line: {e}", file=sys.stderr)
    return rows


def distill(rows: list[dict], model: str, dry_run: bool,
            delay_ms: int = 100) -> list[dict]:
    results = []
    for i, row in enumerate(rows, 1):
        prompt = DISTILL_SYSTEM_PROMPT + "\n\n---\n" + row_to_prompt(row)
        print(f"  [{i}/{len(rows)}] distilling...", end=" ", flush=True)

        if dry_run:
            # Emit a placeholder category
            q = row.get("question", row.get("input", f"row {i}")).strip()
            # Simple uppercase pattern from the question
            words = re.sub(r"[^A-Za-z0-9 ]", " ", q).upper().split()[:5]
            pattern = " ".join(words[:3]) + (" *" if len(words) > 3 else "")
            cat = {
                "@category": {
                    "@pattern": pattern or f"DATASET ROW {i}",
                    "@template": [row.get("answer", row.get("output", ""))]
                },
                "@distill_meta": {"dry_run": True, "row": i}
            }
            results.append(cat)
            print("dry-run ok")
            continue

        try:
            think, response = ollama_generate(prompt, model=model)
            cat_obj = parse_category_from_response(response)
            if cat_obj is None:
                print(f"WARN: could not parse @category from response (row {i})")
                print(f"  Response preview: {response[:120]!r}", file=sys.stderr)
                continue

            # Attach distillation metadata
            meta = {"row": i}
            if think:
                meta["think"] = think  # Qwen chain-of-thought gravity field
            cat_obj["@distill_meta"] = meta
            results.append(cat_obj)
            print(f"ok  pattern={cat_obj['@category'].get('@pattern','?')!r}")

        except RuntimeError as e:
            print(f"ERROR: {e}", file=sys.stderr)
            break

        if delay_ms > 0:
            time.sleep(delay_ms / 1000.0)

    return results


def main():
    p = argparse.ArgumentParser(description="Distill dataset into JsonML @category AIML rules")
    p.add_argument("--dataset", required=True,  help="Input dataset CSV or JSONL")
    p.add_argument("--out",     required=False, default=None,  help="Output @category JSONL (default: stdout)")
    p.add_argument("--model",   default=OLLAMA_MODEL, help=f"Ollama model (default: {OLLAMA_MODEL})")
    p.add_argument("--host",    default=OLLAMA_HOST,  help=f"Ollama host (default: {OLLAMA_HOST})")
    p.add_argument("--port",    type=int, default=OLLAMA_PORT, help=f"Ollama port (default: {OLLAMA_PORT})")
    p.add_argument("--dry-run", action="store_true", help="Generate placeholder rules without calling Ollama")
    p.add_argument("--delay-ms", type=int, default=100, help="Delay between requests in ms (default: 100)")
    p.add_argument("--limit",   type=int, default=0,   help="Process at most N rows (0 = all)")
    args = p.parse_args()

    global OLLAMA_HOST, OLLAMA_PORT, OLLAMA_MODEL
    OLLAMA_HOST  = args.host
    OLLAMA_PORT  = args.port
    OLLAMA_MODEL = args.model

    print(f"Dataset: {args.dataset}")
    rows = read_dataset(args.dataset)
    print(f"  Loaded {len(rows)} rows")
    if args.limit > 0:
        rows = rows[:args.limit]
        print(f"  Limited to {len(rows)} rows")

    if not args.dry_run:
        print(f"  Model: {args.model} @ {args.host}:{args.port}")

    results = distill(rows, model=args.model, dry_run=args.dry_run, delay_ms=args.delay_ms)
    print(f"  Generated {len(results)} @category rules")

    # Write output JSONL
    # Emit a source header so jsonml_to_corpus.py recognizes the file
    header = {
        "@kind": "knumatic.jsonml.aiml.source.v1",
        "schema": "micronaut.aiml.corpus.v2",
        "domain": "knumatic.distilled",
        "source": args.dataset,
        "model": args.model,
        "category_count": len(results),
    }

    if args.out:
        Path(args.out).parent.mkdir(parents=True, exist_ok=True)
        with open(args.out, "w", encoding="utf-8") as f:
            f.write(json.dumps(header) + "\n")
            for cat in results:
                f.write(json.dumps(cat) + "\n")
        print(f"  Wrote: {args.out}")
    else:
        print(json.dumps(header))
        for cat in results:
            print(json.dumps(cat))

    print("Done.")


if __name__ == "__main__":
    main()
