#!/usr/bin/env python3
"""
jsonml_to_corpus.py — Convert knumatic JsonML @category JSONL to micronaut.aiml.corpus.v2 JSONL + GGUF.

Usage:
    python scripts/jsonml_to_corpus.py                            # reads src/knumatic-workflow.aiml.jsonl, writes build/alice.aiml.jsonl + build/alice.aiml.gguf
    python scripts/jsonml_to_corpus.py --src FILE --out FILE      # custom paths
    python scripts/jsonml_to_corpus.py --jsonl-only               # skip GGUF output
    python scripts/jsonml_to_corpus.py --gguf-only                # skip JSONL output

@category JsonML template nodes:
    "text string"             → literal text in AIML content array
    {"@star": "1"}            → {"tag":"star","attrs":{"index":"1"},"content":[]}
    {"@random": [items...]}   → {"tag":"random","content":[{"tag":"li","content":[...]},...]}
    {"@srai": "TARGET"}       → {"tag":"srai","content":["TARGET"]}
    {"@think": items}         → {"tag":"think","content":[...]}
    {"@set": "name", ...}     → {"tag":"set","attrs":{"name":"name"},"content":[...]}
    {"@get": "name"}          → {"tag":"get","attrs":{"name":"name"},"content":[]}

Gravity well options:
    python scripts/jsonml_to_corpus.py --gravity-wells              # compute 6 C6-phase centroid wells (requires Ollama)
    python scripts/jsonml_to_corpus.py --gravity-wells --embed-model nomic-embed-text:latest
"""
import json, struct, sys, os, argparse
from pathlib import Path
import urllib.request, urllib.error

SCHEMA = "micronaut.aiml.corpus.v2"
KIND_MANIFEST = "micronaut.aiml.manifest.v1"
KIND_SOURCE = "micronaut.aiml.source.v1"
KIND_CATEGORY = "micronaut.aiml.category.v1"


def convert_template_items(items):
    """Convert a list of JsonML @template items into AIML content nodes."""
    result = []
    for item in items:
        if isinstance(item, str):
            if item:
                result.append(item)
        elif isinstance(item, list):
            # nested list of items
            result.extend(convert_template_items(item))
        elif isinstance(item, dict):
            if "@star" in item:
                result.append({"tag": "star", "attrs": {"index": str(item["@star"])}, "content": []})
            elif "@random" in item:
                choices = item["@random"]
                lis = []
                for choice in choices:
                    if isinstance(choice, list):
                        lis.append({"tag": "li", "content": convert_template_items(choice)})
                    elif isinstance(choice, str):
                        lis.append({"tag": "li", "content": [choice] if choice else []})
                    else:
                        lis.append({"tag": "li", "content": convert_template_items([choice])})
                result.append({"tag": "random", "content": lis})
            elif "@srai" in item:
                target = item["@srai"]
                result.append({"tag": "srai", "content": [target] if isinstance(target, str) else convert_template_items(target)})
            elif "@model" in item:
                # {"@model": "prompt"} or {"@model": [...items...]}
                # → {"tag":"model","content":[...]}
                inner = item["@model"]
                result.append({"tag": "model", "content": convert_template_items(inner if isinstance(inner, list) else [inner])})
            elif "@think" in item:
                # {"@think": "prompt", "@name": "t"} or {"@think": [...], "@name": "t"}
                # → {"tag":"think","attrs":{"name":"t"},"content":[...]}
                inner = item["@think"]
                name  = item.get("@name", "think")
                content = convert_template_items(inner if isinstance(inner, list) else [inner])
                result.append({"tag": "think", "attrs": {"name": name}, "content": content})
            elif "@embed" in item:
                # {"@embed": "text", "@name": "v"} or {"@embed": [...items...], "@name": "v"}
                # → {"tag":"embed","attrs":{"name":"v"},"content":[...]}
                inner = item["@embed"]
                name  = item.get("@name", "embed")
                content = convert_template_items(inner if isinstance(inner, list) else [inner])
                result.append({"tag": "embed", "attrs": {"name": name}, "content": content})
            elif "@set" in item:
                name = item["@set"]
                inner = []
                for k, v in item.items():
                    if k != "@set":
                        inner = convert_template_items(v if isinstance(v, list) else [v])
                        break
                result.append({"tag": "set", "attrs": {"name": name}, "content": inner})
            elif "@get" in item:
                result.append({"tag": "get", "attrs": {"name": item["@get"]}, "content": []})
            else:
                # Unknown operator — emit as debug string
                result.append(f"[unknown operator: {list(item.keys())[0]}]")
    return result


def convert_category(cat):
    """Convert a JsonML @category dict to an AIML category record dict."""
    pattern = cat.get("@pattern", "*")
    that = cat.get("@that", "")
    topic = cat.get("@topic", "")
    template_items = cat.get("@template", [])
    if isinstance(template_items, str):
        template_items = [template_items]

    content = convert_template_items(template_items)
    template_node = {"tag": "template", "content": content}
    record = {"pattern": pattern, "nodes": [template_node]}
    if that:
        record["that"] = that
    if topic:
        record["topic"] = topic
    return record


def convert_source(src_path):
    """Read a JsonML @category JSONL file and return (source_name, [category_records])."""
    categories = []
    source_name = os.path.basename(src_path)
    with open(src_path, encoding="utf-8") as f:
        for lineno, line in enumerate(f, 1):
            line = line.strip()
            if not line:
                continue
            try:
                obj = json.loads(line)
            except json.JSONDecodeError as e:
                print(f"  Warning: skipping line {lineno}: {e}", file=sys.stderr)
                continue
            if "@category" not in obj:
                continue
            cat = obj["@category"]
            if not isinstance(cat, dict):
                print(f"  Warning: line {lineno}: @category is not an object, skipping", file=sys.stderr)
                continue
            try:
                record = convert_category(cat)
                categories.append(record)
            except Exception as e:
                print(f"  Warning: line {lineno}: conversion error: {e}", file=sys.stderr)
    return source_name, categories


def write_jsonl(out_path, source_name, categories):
    """Write micronaut.aiml.corpus.v2 JSONL."""
    Path(out_path).parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "w", encoding="utf-8") as f:
        manifest = {
            "@kind": KIND_MANIFEST,
            "schema": SCHEMA,
            "source_count": 1,
            "category_count": len(categories),
        }
        f.write(json.dumps(manifest) + "\n")
        source = {
            "@kind": KIND_SOURCE,
            "index": 0,
            "path": source_name,
            "text": "",
        }
        f.write(json.dumps(source) + "\n")
        for i, cat in enumerate(categories):
            record = {
                "@kind": KIND_CATEGORY,
                "index": i,
                "record": cat,
            }
            f.write(json.dumps(record) + "\n")
    print(f"  Wrote JSONL: {out_path} ({len(categories)} categories)")


C6_PHASE_REPS = [
    ("pop",  "Pop",  "ping status survey list discover overview"),
    ("wo",   "Wo",   "gather research grammar fetch reference collect"),
    ("yax",  "Yax",  "create build propose plan canvas workflow construct"),
    ("sek",  "Sek",  "run execute deploy transform commit dispatch fire"),
    ("chen", "Chen", "evaluate compare check validate measure score assess"),
    ("xul",  "Xul",  "complete close output consolidate finalize deliver"),
]


def compute_gravity_wells(model: str, host: str, port: int) -> list[dict]:
    """
    Embed the 6 C6-phase representative phrases via Ollama /api/embed.
    Returns a list of well dicts: {id, phase, centroid: [float...]}.
    Wells with failed embeddings are silently skipped.
    """
    wells = []
    for id_, phase, rep_text in C6_PHASE_REPS:
        url = f"http://{host}:{port}/api/embed"
        body = json.dumps({"model": model, "input": rep_text}).encode()
        req = urllib.request.Request(url, data=body, method="POST",
                                     headers={"Content-Type": "application/json"})
        try:
            with urllib.request.urlopen(req, timeout=30) as resp:
                data = json.loads(resp.read())
                centroid = data["embeddings"][0]
                wells.append({"id": id_, "phase": phase, "centroid": centroid})
                print(f"  Well {phase:5s}: dim={len(centroid)}")
        except urllib.error.URLError as e:
            print(f"  Warning: Ollama unavailable for well {phase}: {e}", file=sys.stderr)
            break  # stop if unreachable — partial wells are misleading
        except (KeyError, IndexError, json.JSONDecodeError) as e:
            print(f"  Warning: failed to parse embed response for well {phase}: {e}", file=sys.stderr)
    return wells


def _gguf_string(s):
    """Encode a GGUF string: uint64 length + UTF-8 bytes."""
    b = s.encode("utf-8")
    return struct.pack("<Q", len(b)) + b


def write_gguf(out_path, source_name, categories, wells=None):
    """
    Write micronaut.aiml.corpus.v2 GGUF.

    Tensor 1 — aiml.corpus_json (I8 blob, always present):
        JSON: {schema, source_count, category_count, sources, categories}

    Tensor 2 — aiml.gravity_wells (I8 blob, present only when wells is non-empty):
        JSON: {schema:"aiml.gravity_wells.v1", dim:DIM, wells:[{id, phase, centroid:[f...]}]}
        Each centroid is a float[] of Ollama embedding dimension.
        C++ loader: read_gguf_named_tensor_bytes(path, "aiml.gravity_wells") → parse JSON.
    """
    alignment = 32
    wells = wells or []
    has_wells = len(wells) > 0

    corpus_obj = {
        "schema": SCHEMA,
        "source_count": 1,
        "category_count": len(categories),
        "sources": [{"path": source_name, "text": ""}],
        "categories": categories,
    }
    corpus_json = json.dumps(corpus_obj, separators=(",", ":")).encode("utf-8")
    N_corpus = len(corpus_json)

    if has_wells:
        dim = len(wells[0]["centroid"])
        wells_obj = {
            "schema": "aiml.gravity_wells.v1",
            "dim": dim,
            "wells": [{"id": w["id"], "phase": w["phase"], "centroid": w["centroid"]}
                      for w in wells],
        }
        wells_json = json.dumps(wells_obj, separators=(",", ":")).encode("utf-8")
        N_wells = len(wells_json)
        # Corpus data is padded to alignment before wells data begins
        corpus_padded = N_corpus + ((-N_corpus) % alignment)
    else:
        wells_json = b""
        N_wells = 0
        corpus_padded = N_corpus  # no second tensor, no padding needed

    tensor_count = 2 if has_wells else 1
    metadata_count = 2 if has_wells else 1

    header = b"GGUF"
    header += struct.pack("<I", 3)              # version = 3
    header += struct.pack("<Q", tensor_count)
    header += struct.pack("<Q", metadata_count)

    # Metadata 1: schema
    header += _gguf_string("micronaut.aiml.schema")
    header += struct.pack("<I", 8)              # type = string
    header += _gguf_string(SCHEMA)

    if has_wells:
        # Metadata 2: gravity_wells dim (uint32)
        header += _gguf_string("aiml.gravity_wells.dim")
        header += struct.pack("<I", 4)          # type = uint32
        header += struct.pack("<I", dim)

    # Tensor 1: aiml.corpus_json
    header += _gguf_string("aiml.corpus_json")
    header += struct.pack("<I", 1)              # 1 dimension
    header += struct.pack("<Q", N_corpus)       # shape[0] = byte count
    header += struct.pack("<I", 24)             # type = I8
    header += struct.pack("<Q", 0)              # offset 0

    if has_wells:
        # Tensor 2: aiml.gravity_wells — offset immediately after aligned corpus
        header += _gguf_string("aiml.gravity_wells")
        header += struct.pack("<I", 1)
        header += struct.pack("<Q", N_wells)
        header += struct.pack("<I", 24)         # type = I8
        header += struct.pack("<Q", corpus_padded)

    # Pad header to alignment
    pad_len = (alignment - (len(header) % alignment)) % alignment
    header += b"\x00" * pad_len

    Path(out_path).parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(header)
        f.write(corpus_json)
        if has_wells:
            f.write(b"\x00" * (corpus_padded - N_corpus))  # alignment pad
            f.write(wells_json)

    total = len(header) + corpus_padded + N_wells if has_wells else len(header) + N_corpus
    well_note = f", {len(wells)} gravity wells (dim={dim})" if has_wells else ""
    print(f"  Wrote GGUF:  {out_path} ({N_corpus} bytes corpus{well_note}, {total} bytes total)")


def main():
    p = argparse.ArgumentParser(description="Convert JsonML @category JSONL to micronaut.aiml.corpus.v2")
    p.add_argument("--src",          default=None, help="Source JSONL file (default: src/knumatic-workflow.aiml.jsonl)")
    p.add_argument("--out-jsonl",    default=None, help="Output JSONL path (default: build/alice.aiml.jsonl)")
    p.add_argument("--out-gguf",     default=None, help="Output GGUF path  (default: build/alice.aiml.gguf)")
    p.add_argument("--jsonl-only",   action="store_true", help="Skip GGUF output")
    p.add_argument("--gguf-only",    action="store_true", help="Skip JSONL output")
    p.add_argument("--gravity-wells", action="store_true",
                   help="Compute 6 C6-phase centroid wells via Ollama and pack into GGUF as aiml.gravity_wells tensor")
    p.add_argument("--embed-model",  default=os.getenv("MICRONAUT_JML_MODEL", "gemma2:2b"),
                   help="Ollama model for embedding gravity wells (default: MICRONAUT_JML_MODEL or gemma2:2b)")
    p.add_argument("--embed-host",   default=os.getenv("MICRONAUT_JML_HOST", "localhost"),
                   help="Ollama host (default: MICRONAUT_JML_HOST or localhost)")
    p.add_argument("--embed-port",   type=int, default=int(os.getenv("MICRONAUT_JML_PORT", "17882")),
                   help="Ollama port (default: MICRONAUT_JML_PORT or 17882)")
    args = p.parse_args()

    # Resolve paths relative to this script's parent (repo root)
    repo = Path(__file__).parent.parent
    src_path  = Path(args.src)       if args.src       else repo / "src"   / "knumatic-workflow.aiml.jsonl"
    out_jsonl = Path(args.out_jsonl) if args.out_jsonl else repo / "build" / "alice.aiml.jsonl"
    out_gguf  = Path(args.out_gguf)  if args.out_gguf  else repo / "build" / "alice.aiml.gguf"

    print(f"Source: {src_path}")
    source_name, categories = convert_source(src_path)
    print(f"  Loaded {len(categories)} categories from '{source_name}'")

    wells = []
    if args.gravity_wells and not args.jsonl_only:
        print(f"  Computing gravity wells via {args.embed_model} @ {args.embed_host}:{args.embed_port}")
        wells = compute_gravity_wells(args.embed_model, args.embed_host, args.embed_port)
        print(f"  Computed {len(wells)}/6 C6-phase wells")

    if not args.gguf_only:
        write_jsonl(str(out_jsonl), source_name, categories)
    if not args.jsonl_only:
        write_gguf(str(out_gguf), source_name, categories, wells=wells)

    print("Done.")


if __name__ == "__main__":
    main()
