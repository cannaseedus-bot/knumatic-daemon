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
"""
import json, struct, sys, os, argparse
from pathlib import Path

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


def _gguf_string(s):
    """Encode a GGUF string: uint64 length + UTF-8 bytes."""
    b = s.encode("utf-8")
    return struct.pack("<Q", len(b)) + b


def write_gguf(out_path, source_name, categories):
    """
    Write micronaut.aiml.corpus.v2 GGUF.

    Layout:
        magic(4) version(u32) tensor_count(u64) metadata_count(u64)
        metadata: key="micronaut.aiml.schema" type=8(string) value="micronaut.aiml.corpus.v2"
        tensor_header: name="aiml.corpus_json" dims=1 shape=[N] type=24(I8) offset=0
        [alignment padding to 32]
        tensor data: N bytes of JSON
    """
    corpus_obj = {
        "schema": SCHEMA,
        "source_count": 1,
        "category_count": len(categories),
        "sources": [{"path": source_name, "text": ""}],
        "categories": categories,
    }
    corpus_json = json.dumps(corpus_obj, separators=(",", ":")).encode("utf-8")
    N = len(corpus_json)

    # --- build header bytes ---
    header = b"GGUF"
    header += struct.pack("<I", 3)             # version = 3
    header += struct.pack("<Q", 1)             # tensor_count = 1
    header += struct.pack("<Q", 1)             # metadata_count = 1

    # metadata key="micronaut.aiml.schema" type=8 value="micronaut.aiml.corpus.v2"
    header += _gguf_string("micronaut.aiml.schema")
    header += struct.pack("<I", 8)             # type = string
    header += _gguf_string(SCHEMA)

    # tensor header: name, ndims, shape, type, offset
    header += _gguf_string("aiml.corpus_json")
    header += struct.pack("<I", 1)             # 1 dimension
    header += struct.pack("<Q", N)             # shape[0] = N bytes
    header += struct.pack("<I", 24)            # type = I8 (byte)
    header += struct.pack("<Q", 0)             # data offset from data_start = 0

    # pad header to 32-byte alignment
    alignment = 32
    pad_len = (alignment - (len(header) % alignment)) % alignment
    header += b"\x00" * pad_len

    Path(out_path).parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(header)
        f.write(corpus_json)
    print(f"  Wrote GGUF:  {out_path} ({N} bytes JSON, {len(header) + N} bytes total)")


def main():
    p = argparse.ArgumentParser(description="Convert JsonML @category JSONL to micronaut.aiml.corpus.v2")
    p.add_argument("--src",       default=None, help="Source JSONL file (default: src/knumatic-workflow.aiml.jsonl)")
    p.add_argument("--out-jsonl", default=None, help="Output JSONL path (default: build/alice.aiml.jsonl)")
    p.add_argument("--out-gguf",  default=None, help="Output GGUF path  (default: build/alice.aiml.gguf)")
    p.add_argument("--jsonl-only", action="store_true", help="Skip GGUF output")
    p.add_argument("--gguf-only",  action="store_true", help="Skip JSONL output")
    args = p.parse_args()

    # Resolve paths relative to this script's parent (repo root)
    repo = Path(__file__).parent.parent
    src_path  = Path(args.src)       if args.src       else repo / "src"   / "knumatic-workflow.aiml.jsonl"
    out_jsonl = Path(args.out_jsonl) if args.out_jsonl else repo / "build" / "alice.aiml.jsonl"
    out_gguf  = Path(args.out_gguf)  if args.out_gguf  else repo / "build" / "alice.aiml.gguf"

    print(f"Source: {src_path}")
    source_name, categories = convert_source(src_path)
    print(f"  Loaded {len(categories)} categories from '{source_name}'")

    if not args.gguf_only:
        write_jsonl(str(out_jsonl), source_name, categories)
    if not args.jsonl_only:
        write_gguf(str(out_gguf), source_name, categories)

    print("Done.")


if __name__ == "__main__":
    main()
