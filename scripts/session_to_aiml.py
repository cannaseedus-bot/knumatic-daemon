#!/usr/bin/env python3
"""
session_to_aiml.py — Convert session-replay.v1 JSONL to AIML 2.0 XML.

Each session record becomes one AIML category:
  question → <pattern> (uppercased, punctuation stripped)
  final_response → <template> text
  phase_routed → <think><set name="kuhul_mu_phase"> predicate

The resulting AIML is fed into the daemon graphmaster corpus so the daemon
learns the Q&A pairs from the session history.

Also extracts facts_block gram terms into a SessionMemory snapshot so the
daemon can retrieve entity-field-value facts at query time.

Usage:
  python scripts/session_to_aiml.py kuhul-mu-sessions.jsonl
      Writes grammar/kuhul-mu-knowledge.aiml + src/kuhul-mu-knowledge.aiml.jsonl
      + kuhul-mu-memory.snapshot.json

  python scripts/session_to_aiml.py --snapshot-only kuhul-mu-sessions.jsonl
      Only write the memory snapshot (no AIML).
"""
import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))

# SessionMemory lives in .MCP services; add it to path
_MCP_SERVICES = Path(__file__).parent.parent.parent / ".MCP" / "services" / "jsonml"
if _MCP_SERVICES.exists():
    sys.path.insert(0, str(_MCP_SERVICES))

try:
    from session_memory import SessionMemory
    _HAVE_SESSION_MEMORY = True
except ImportError:
    _HAVE_SESSION_MEMORY = False

_GRAM_RE = re.compile(r'^(unigram|bigram|trigram):(.+?)@(\w+)$')
_FACT_RE = re.compile(r'^fact:\s*(.+?):(.+)$')

# ── Pattern cleaning ──────────────────────────────────────────────────────────

def _to_aiml_pattern(question: str) -> str:
    text = question.upper()
    text = re.sub(r"[?!.,;:'\"]", "", text)
    text = re.sub(r'\s+', ' ', text).strip()
    return text

# ── facts_block parsing → SessionMemory ──────────────────────────────────────

def _load_record_into_memory(memory: "SessionMemory", record: dict) -> None:
    provenance = record.get("id", "unknown")
    subject    = record.get("bot_to_model", {}).get("question", "")
    response   = record.get("bot_to_user",  {}).get("final_response", "")
    phase      = record.get("validation",   {}).get("phase_routed", "")
    facts_raw  = record.get("bot_to_model", {}).get("facts_block", "")
    model_subj = record.get("model_to_bot", {}).get("raw_output", "{}")

    try:
        parsed = json.loads(model_subj)
        entity = parsed.get("subject", subject)
    except (json.JSONDecodeError, AttributeError):
        entity = subject

    for line in facts_raw.splitlines():
        line = line.strip()
        m = _GRAM_RE.match(line)
        if m:
            gram_level, term, gram_phase = m.groups()
            memory.observe(term, "phase",      gram_phase,  provenance)
            memory.observe(term, "gram_level", gram_level,  provenance)
            continue
        m = _FACT_RE.match(line)
        if m:
            label, desc = m.group(1).strip(), m.group(2).strip()
            memory.observe(label, "fact", desc, provenance)

    if entity:
        memory.observe(entity, "question", subject,  provenance)
        memory.observe(entity, "response", response, provenance)
        if phase:
            memory.observe(entity, "phase_routed", phase, provenance)

# ── AIML XML generation ───────────────────────────────────────────────────────

_XML_ESCAPE = str.maketrans({"&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;"})

def _xe(s: str) -> str:
    return s.translate(_XML_ESCAPE)

def _record_to_category(record: dict) -> str:
    question  = record.get("bot_to_model", {}).get("question", "")
    response  = record.get("bot_to_user",  {}).get("final_response", "")
    phase     = record.get("validation",   {}).get("phase_routed", "")
    pattern   = _to_aiml_pattern(question)
    phase_set = ""
    if phase:
        phase_set = (
            f'<think><set name="kuhul_mu_phase">{_xe(phase)}</set>'
            f'<set name="kuhul_mu_event">op="knowledge" phase="{_xe(phase)}" dispatch="xcfe_pending"</set></think>'
        )
    return (
        f"  <category>\n"
        f"    <pattern>{_xe(pattern)}</pattern>\n"
        f"    <template>{phase_set}{_xe(response)}</template>\n"
        f"  </category>"
    )

def records_to_aiml(records: list[dict]) -> str:
    header = (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        "<!-- KUHUL-mu knowledge categories generated from kuhul-mu-sessions.jsonl -->\n"
        "<!-- Each Q&A session record becomes one pattern-response category.         -->\n"
        "<!-- phase predicate is set so the host can route by C6 phase.              -->\n"
        '<aiml version="2.0">\n'
    )
    cats   = "\n\n".join(_record_to_category(r) for r in records)
    return header + "\n" + cats + "\n\n</aiml>\n"

# ── Entry point ───────────────────────────────────────────────────────────────

def main() -> None:
    ap = argparse.ArgumentParser(
        description="Convert session-replay.v1 JSONL to AIML corpus + SessionMemory snapshot"
    )
    ap.add_argument("session_file", help="session-replay.v1 JSONL path")
    ap.add_argument("--grammar-dir", default="grammar",
                    help="Output directory for .aiml file (default: grammar/)")
    ap.add_argument("--src-dir", default="src",
                    help="Output directory for .aiml.jsonl (default: src/)")
    ap.add_argument("--snapshot-out", default=None,
                    help="Memory snapshot JSON output path (default: <stem>-memory.snapshot.json)")
    ap.add_argument("--snapshot-only", action="store_true",
                    help="Only write the memory snapshot, skip AIML generation")
    args = ap.parse_args()

    src = Path(args.session_file)
    if not src.exists():
        print(f"ERROR: {src} not found", file=sys.stderr)
        sys.exit(1)

    records = []
    with open(src, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if line:
                records.append(json.loads(line))

    print(f"loaded {len(records)} session records")

    # ── Memory snapshot ───────────────────────────────────────────────────
    snapshot_path = Path(args.snapshot_out) if args.snapshot_out else \
        src.with_name(src.stem + "-memory.snapshot.json")

    if _HAVE_SESSION_MEMORY:
        memory = SessionMemory()
        for r in records:
            _load_record_into_memory(memory, r)
        snap = memory.snapshot()
        snapshot_path.write_text(
            json.dumps(snap, indent=2, ensure_ascii=False), encoding="utf-8"
        )
        print(f"wrote memory snapshot  {len(snap['facts'])} facts  {snapshot_path.name}")
    else:
        print("WARN: session_memory.py not importable — snapshot skipped", file=sys.stderr)

    if args.snapshot_only:
        return

    # ── AIML generation ───────────────────────────────────────────────────
    stem       = src.stem.replace(".jsonl", "").replace("-sessions", "-knowledge")
    aiml_path  = Path(args.grammar_dir) / (stem + ".aiml")
    aiml_path.parent.mkdir(parents=True, exist_ok=True)
    aiml_path.write_text(records_to_aiml(records), encoding="utf-8")
    print(f"wrote {len(records)} categories  {aiml_path}")

    # ── JSONL via aiml_xml_to_jsonl.py ────────────────────────────────────
    jsonl_script = Path(__file__).with_name("aiml_xml_to_jsonl.py")
    result = subprocess.run(
        [sys.executable, str(jsonl_script), str(aiml_path), "--out-dir", args.src_dir]
    )
    if result.returncode != 0:
        print("ERROR: aiml_xml_to_jsonl.py failed", file=sys.stderr)
        sys.exit(result.returncode)

if __name__ == "__main__":
    main()
