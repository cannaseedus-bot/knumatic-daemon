"""
tests/test_kuhul_mu_sessions.py — unittest suite for kuhul-mu-sessions.jsonl

Run:
  python -m unittest tests/test_kuhul_mu_sessions.py
  python -m unittest discover -s tests

Covers:
  TestSessionSchema        — structural validation of all 30 session-replay.v1 records
  TestSessionGramTerms     — facts_block must contain gram terms + fact lines
  TestSessionMemoryIntegration — SessionMemory loads records; entity facts are retrievable
  TestSessionToAiml        — session records convert to valid AIML 2.0 XML
"""
import json
import re
import sys
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

_ROOT = Path(__file__).parent.parent
sys.path.insert(0, str(_ROOT / "scripts"))

# Session log under test
_SESSION_FILE = _ROOT / "kuhul-mu-sessions.jsonl"

# Optional SessionMemory import (graceful skip if .MCP path is absent)
_MCP_SERVICES = _ROOT.parent / ".MCP" / "services" / "jsonml"
if _MCP_SERVICES.exists():
    sys.path.insert(0, str(_MCP_SERVICES))
try:
    from session_memory import SessionMemory
    _HAVE_SESSION_MEMORY = True
except ImportError:
    _HAVE_SESSION_MEMORY = False

from session_to_aiml import _to_aiml_pattern, records_to_aiml, _load_record_into_memory, _GRAM_RE, _FACT_RE

# ── Load records once ─────────────────────────────────────────────────────────

def _load_records() -> list[dict]:
    records = []
    with open(_SESSION_FILE, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if line:
                records.append(json.loads(line))
    return records

_RECORDS = _load_records()

# ── Schema tests ──────────────────────────────────────────────────────────────

class TestSessionSchema(unittest.TestCase):
    def test_exactly_30_records(self):
        self.assertEqual(30, len(_RECORDS))

    def test_all_schema_field_correct(self):
        for r in _RECORDS:
            self.assertEqual("session-replay.v1", r.get("schema"),
                             f"wrong schema in {r.get('id')}")

    def test_all_ids_unique(self):
        ids = [r["id"] for r in _RECORDS]
        self.assertEqual(len(ids), len(set(ids)), "duplicate IDs found")

    def test_required_top_level_fields(self):
        required = {"schema", "id", "timestamp", "pipeline_version",
                    "bot_to_model", "model_to_bot", "validation", "bot_to_user"}
        for r in _RECORDS:
            missing = required - set(r.keys())
            self.assertFalse(missing, f"{r['id']} missing fields: {missing}")

    def test_pipeline_version_fields(self):
        for r in _RECORDS:
            pv = r["pipeline_version"]
            self.assertIn("daemon_cso", pv, f"{r['id']} missing daemon_cso")
            self.assertEqual("kuhul-mu.v1", pv["daemon_cso"])
            self.assertIn("system_message_sha256", pv)
            self.assertTrue(pv["system_message_sha256"].startswith("sha256:"))

    def test_phase_routed_valid(self):
        valid = {"@Pop", "@Wo", "@Yax", "@Sek", "@Chen", "@Xul"}
        for r in _RECORDS:
            phase = r["validation"]["phase_routed"]
            self.assertIn(phase, valid,
                          f"{r['id']} has invalid phase_routed: {phase!r}")

    def test_all_6_phases_represented(self):
        seen = {r["validation"]["phase_routed"] for r in _RECORDS}
        required = {"@Pop", "@Wo", "@Yax", "@Sek", "@Chen", "@Xul"}
        self.assertEqual(required, seen, f"missing phases: {required - seen}")

    def test_no_empty_final_responses(self):
        for r in _RECORDS:
            resp = r["bot_to_user"].get("final_response", "")
            self.assertTrue(resp.strip(), f"{r['id']} has empty final_response")

    def test_no_empty_questions(self):
        for r in _RECORDS:
            q = r["bot_to_model"].get("question", "")
            self.assertTrue(q.strip(), f"{r['id']} has empty question")

    def test_verdict_pass(self):
        for r in _RECORDS:
            self.assertEqual("pass", r["validation"]["verdict"],
                             f"{r['id']} verdict != pass")

    def test_model_to_bot_raw_output_is_valid_json(self):
        for r in _RECORDS:
            raw = r["model_to_bot"].get("raw_output", "")
            try:
                parsed = json.loads(raw)
            except json.JSONDecodeError as exc:
                self.fail(f"{r['id']} raw_output is not valid JSON: {exc}")
            self.assertIsInstance(parsed, dict)

# ── Gram term tests ───────────────────────────────────────────────────────────

class TestSessionGramTerms(unittest.TestCase):
    def _gram_lines(self, record: dict) -> list[str]:
        fb = record["bot_to_model"].get("facts_block", "")
        return [l.strip() for l in fb.splitlines()
                if _GRAM_RE.match(l.strip())]

    def _fact_lines(self, record: dict) -> list[str]:
        fb = record["bot_to_model"].get("facts_block", "")
        return [l.strip() for l in fb.splitlines()
                if l.strip().startswith("fact:")]

    def test_all_records_have_gram_terms(self):
        for r in _RECORDS:
            self.assertTrue(self._gram_lines(r),
                            f"{r['id']} facts_block has no gram terms")

    def test_all_records_have_fact_lines(self):
        for r in _RECORDS:
            self.assertTrue(self._fact_lines(r),
                            f"{r['id']} facts_block has no fact: lines")

    def test_facts_block_has_facts_header(self):
        for r in _RECORDS:
            fb = r["bot_to_model"].get("facts_block", "")
            self.assertIn("FACTS:", fb, f"{r['id']} missing FACTS: header")
            self.assertIn("END FACTS", fb, f"{r['id']} missing END FACTS")

    def test_gram_terms_have_at_phase(self):
        for r in _RECORDS:
            for line in self._gram_lines(r):
                m = _GRAM_RE.match(line)
                self.assertIsNotNone(m, f"{r['id']} gram line failed regex: {line}")
                _gram_level, _term, gram_phase = m.groups()
                valid = {"Pop", "Wo", "Yax", "Sek", "Chen", "Xul"}
                self.assertIn(gram_phase, valid,
                              f"{r['id']} gram term has unknown phase: {gram_phase!r} in {line!r}")

# ── SessionMemory integration tests ──────────────────────────────────────────

@unittest.skipUnless(_HAVE_SESSION_MEMORY, "session_memory.py not importable")
class TestSessionMemoryIntegration(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.memory = SessionMemory()
        for r in _RECORDS:
            _load_record_into_memory(cls.memory, r)

    def test_memory_has_facts(self):
        snap = self.memory.snapshot()
        self.assertGreater(len(snap["facts"]), 0)

    def test_memory_has_events(self):
        snap = self.memory.snapshot()
        self.assertGreater(len(snap["events"]), 0)

    def test_phase_entity_retrievable(self):
        # Every record mentions a known phase name as a gram term — YAX must be there
        facts = self.memory.relevant("YAX Expansion")
        self.assertTrue(facts, "YAX Expansion entity not found in memory")

    def test_phase_field_on_known_entity(self):
        facts = self.memory.relevant("YAX Expansion", field="phase")
        values = {f.value for f in facts}
        self.assertIn("Yax", values, "YAX Expansion.phase should be Yax")

    def test_facts_block_output_non_empty(self):
        fb = self.memory.facts_block("C6 phase cycle")
        self.assertIn("FACTS:", fb)
        self.assertIn("END FACTS", fb)

    def test_snapshot_roundtrip_via_replay(self):
        snap = self.memory.snapshot()
        replayed = SessionMemory.replay(snap["events"])
        self.assertEqual(self.memory.snapshot_hash(), replayed.snapshot_hash())

    def test_wc_scores_increase_with_observations(self):
        # Any entity observed in multiple records should have weight > 0.25
        facts = self.memory.relevant("C6")
        observed_twice = [f for f in facts if f.observations >= 2]
        if observed_twice:
            for f in observed_twice:
                self.assertGreater(f.weight, 0.25,
                                   f"C6 fact weight should exceed base 0.25 after 2+ obs: {f}")

# ── AIML conversion tests ─────────────────────────────────────────────────────

class TestSessionToAiml(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.aiml_xml = records_to_aiml(_RECORDS)
        cls.root = ET.fromstring(cls.aiml_xml)

    def test_aiml_root_is_aiml(self):
        self.assertEqual("aiml", self.root.tag)

    def test_aiml_version_2(self):
        self.assertEqual("2.0", self.root.get("version"))

    def test_generates_30_categories(self):
        cats = self.root.findall("category")
        self.assertEqual(30, len(cats), f"expected 30 categories, got {len(cats)}")

    def test_all_patterns_uppercase(self):
        for cat in self.root.findall("category"):
            pat = cat.find("pattern").text or ""
            self.assertEqual(pat, pat.upper(),
                             f"pattern not uppercase: {pat!r}")

    def test_no_question_marks_in_patterns(self):
        for cat in self.root.findall("category"):
            pat = cat.find("pattern").text or ""
            self.assertNotIn("?", pat, f"question mark in pattern: {pat!r}")

    def test_all_templates_non_empty(self):
        for i, cat in enumerate(self.root.findall("category")):
            tmpl = cat.find("template")
            # template may contain only child elements (think + text); check total content
            text = "".join(tmpl.itertext())
            self.assertTrue(text.strip(), f"category {i} template is empty")

    def test_phase_set_present_in_templates(self):
        # At least one template must have a think element (phase_set)
        thinks = []
        for cat in self.root.findall("category"):
            thinks.extend(cat.find("template").findall("think"))
        self.assertTrue(thinks, "no <think> elements found in any template")

    def test_pattern_cleaning_strips_punctuation(self):
        q = "What is the C6 phase cycle?"
        result = _to_aiml_pattern(q)
        self.assertNotIn("?", result)
        self.assertEqual(result, result.upper())

    def test_pattern_cleaning_collapses_whitespace(self):
        q = "  hello   world  "
        result = _to_aiml_pattern(q)
        self.assertNotIn("  ", result)
        self.assertEqual("HELLO WORLD", result)

    def test_xml_is_well_formed(self):
        # ET.fromstring already asserted this in setUpClass — just confirm no crash
        self.assertIsNotNone(self.root)


if __name__ == "__main__":
    unittest.main()
