#include "micronaut_grammar.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

namespace khanary::io {

// ── Internal helpers ──────────────────────────────────────────────────────────

namespace {

[[noreturn]] static void grammar_err(const std::string& msg) {
    throw std::runtime_error("MicronautGrammar: " + msg);
}

// ── Minimal XML scanner ───────────────────────────────────────────────────────

struct Scanner {
    const char* p;
    const char* end;

    void skip_ws() {
        while (p < end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t'))
            ++p;
    }

    bool peek_str(const char* s, size_t n) const {
        return (size_t)(end - p) >= n && std::memcmp(p, s, n) == 0;
    }

    void consume(const char* s, size_t n) {
        if (!peek_str(s, n))
            grammar_err(std::string("expected '") + s + "'");
        p += n;
    }

    // Read name="value" — p may be anywhere before the attribute name
    std::string read_attr(const char* name) {
        skip_ws();
        size_t nlen = std::strlen(name);
        consume(name, nlen);
        skip_ws();
        consume("=", 1);
        skip_ws();
        consume("\"", 1);
        const char* start = p;
        while (p < end && *p != '"') ++p;
        if (p >= end) grammar_err("unterminated attribute value");
        std::string val(start, p);
        ++p;
        return val;
    }

    // Try to read name="value" without throwing; rewinds on failure
    std::optional<std::string> try_read_attr(const char* name) {
        const char* saved = p;
        skip_ws();
        size_t nlen = std::strlen(name);
        if (!peek_str(name, nlen)) { p = saved; return std::nullopt; }
        p += nlen;
        skip_ws();
        if (!peek_str("=", 1)) { p = saved; return std::nullopt; }
        ++p;
        skip_ws();
        if (!peek_str("\"", 1)) { p = saved; return std::nullopt; }
        ++p;
        const char* start = p;
        while (p < end && *p != '"') ++p;
        if (p >= end) { p = saved; return std::nullopt; }
        std::string val(start, p);
        ++p;
        return val;
    }

    // Consume <tag (leave p after the tag name, before attributes or >)
    void open_tag(const char* tag) {
        skip_ws();
        consume("<", 1);
        consume(tag, std::strlen(tag));
    }

    // Consume > (call after open_tag + optional attribute reads)
    void close_bracket() {
        skip_ws();
        consume(">", 1);
    }

    // Consume </tag>
    void close_tag(const char* tag) {
        skip_ws();
        consume("</", 2);
        consume(tag, std::strlen(tag));
        skip_ws();
        consume(">", 1);
    }

    // Read inner text between current p and </tag>; advances p past </tag>
    std::string inner_text(const char* tag) {
        std::string ctag = std::string("</") + tag + ">";
        auto it = std::search(p, end, ctag.begin(), ctag.end());
        if (it == end) grammar_err(std::string("missing </") + tag + ">");
        std::string text(p, it);
        p = it + ctag.size();
        size_t a = text.find_first_not_of(" \t\r\n");
        size_t b = text.find_last_not_of(" \t\r\n");
        return (a == std::string::npos) ? "" : text.substr(a, b - a + 1);
    }

    // Peek: is the next non-whitespace token an opening <tag> (not </tag>)?
    bool peek_open(const char* tag) const {
        const char* q = p;
        while (q < end && (*q == ' ' || *q == '\n' || *q == '\r' || *q == '\t')) ++q;
        if (q >= end || *q != '<') return false;
        if (q + 1 < end && *(q + 1) == '/') return false;
        ++q;
        size_t tlen = std::strlen(tag);
        if ((size_t)(end - q) < tlen || std::memcmp(q, tag, tlen) != 0) return false;
        char next = (q + tlen < end) ? *(q + tlen) : 0;
        return next == '>' || next == ' ' || next == '\n' || next == '\r'
            || next == '\t' || next == '/';
    }
};

// ── String utilities ──────────────────────────────────────────────────────────

static std::string to_lower(const std::string& s) {
    std::string r(s);
    std::transform(r.begin(), r.end(), r.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return r;
}

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    size_t b = s.find_last_not_of(" \t\r\n");
    return (a == std::string::npos) ? "" : s.substr(a, b - a + 1);
}

static std::vector<std::string> split_on(const std::string& s, const std::string& delim) {
    std::vector<std::string> out;
    size_t pos = 0;
    while (true) {
        size_t found = s.find(delim, pos);
        if (found == std::string::npos) { out.push_back(s.substr(pos)); break; }
        out.push_back(s.substr(pos, found - pos));
        pos = found + delim.size();
    }
    return out;
}

static std::vector<std::string> tokenize_ws(const std::string& s) {
    std::vector<std::string> toks;
    std::istringstream iss(s);
    std::string tok;
    while (iss >> tok) toks.push_back(tok);
    return toks;
}

// ── Pattern parsing ───────────────────────────────────────────────────────────

static PatternBranch parse_branch(const std::string& text) {
    PatternBranch branch;
    for (const auto& tok : tokenize_ws(text)) {
        PatternTerm term;
        if (tok == "*") {
            term.kind = PatternTerm::Kind::Star;
        } else if (tok.size() > 3 && tok[0] == '*' && tok[1] == '{' && tok.back() == '}') {
            term.kind = PatternTerm::Kind::NamedCapture;
            term.text = tok.substr(2, tok.size() - 3);
        } else {
            term.kind = PatternTerm::Kind::Literal;
            term.text = to_lower(tok);
        }
        branch.terms.push_back(std::move(term));
    }
    return branch;
}

// ── Phase parsing ─────────────────────────────────────────────────────────────

static kuhul::Phase phase_from_str(const std::string& s) {
    if (s == "Pop")              return kuhul::Phase::Pop;
    if (s == "Wo")               return kuhul::Phase::Wo;
    if (s == "Yax")              return kuhul::Phase::Yax;
    if (s == "Sek")              return kuhul::Phase::Sek;
    if (s == "Ch'en" || s == "Chen") return kuhul::Phase::Chen;
    if (s == "Xul")              return kuhul::Phase::Xul;
    grammar_err("unknown phase '" + s + "'");
}

// ── Matching ──────────────────────────────────────────────────────────────────

static bool iequal(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i]))
            return false;
    return true;
}

static bool try_match_branch(
    const PatternBranch& branch,
    const std::vector<std::string>& tokens,
    const std::vector<std::string>& wildcard_decls,
    MatchCaptures& out)
{
    size_t ti       = 0; // index into tokens
    size_t star_idx = 0; // counter for positional * wildcards

    for (size_t i = 0; i < branch.terms.size(); ++i) {
        const auto& term = branch.terms[i];

        if (term.kind == PatternTerm::Kind::Literal) {
            if (ti >= tokens.size() || !iequal(tokens[ti], term.text))
                return false;
            ++ti;
            continue;
        }

        // Wildcard — resolve capture name
        std::string cap_name;
        if (term.kind == PatternTerm::Kind::NamedCapture) {
            cap_name = term.text;
        } else {
            // bare * maps positionally to wildcard_decls[star_idx]
            cap_name = (star_idx < wildcard_decls.size())
                ? wildcard_decls[star_idx]
                : ("_" + std::to_string(star_idx));
            ++star_idx;
        }

        // Find the next literal term after this wildcard in the branch
        std::string next_lit;
        bool has_next = false;
        for (size_t j = i + 1; j < branch.terms.size(); ++j) {
            if (branch.terms[j].kind == PatternTerm::Kind::Literal) {
                next_lit = branch.terms[j].text;
                has_next = true;
                break;
            }
        }

        std::string captured;
        if (!has_next) {
            // Capture all remaining tokens
            for (size_t k = ti; k < tokens.size(); ++k) {
                if (k > ti) captured += ' ';
                captured += tokens[k];
            }
            ti = tokens.size();
        } else {
            // Greedy: advance until the first occurrence of next_lit
            size_t found = std::string::npos;
            for (size_t k = ti; k < tokens.size(); ++k) {
                if (iequal(tokens[k], next_lit)) { found = k; break; }
            }
            if (found == std::string::npos) return false;
            for (size_t k = ti; k < found; ++k) {
                if (k > ti) captured += ' ';
                captured += tokens[k];
            }
            ti = found; // next iteration's literal will consume tokens[found]
        }

        out.bindings[cap_name] = captured;
    }

    return ti == tokens.size(); // whole-input match required
}

// ── Verb → default next address ───────────────────────────────────────────────

static const std::unordered_map<std::string, std::string> kVerbNext{
    {"INFER",    "REASON-µ"},
    {"PERCEIVE", "SENSE-µ"},
    {"GUARD",    "GUARD-µ"},
    {"COLLAPSE", "DECISION-µ"},
};

} // namespace

// ── MicronautGrammarCompiler::parse ──────────────────────────────────────────

MicronautGrammarDecl MicronautGrammarCompiler::parse(const std::string& xml) {
    MicronautGrammarDecl decl;
    Scanner sc{xml.data(), xml.data() + xml.size()};

    // <micronaut id="...">
    sc.open_tag("micronaut");
    decl.id = sc.read_attr("id");
    if (decl.id.empty()) grammar_err("micronaut id must be non-empty");
    sc.close_bracket();

    // <pattern>...</pattern>
    sc.open_tag("pattern");
    sc.close_bracket();
    std::string pattern_text = sc.inner_text("pattern");
    for (const auto& part : split_on(pattern_text, " | "))
        decl.branches.push_back(parse_branch(trim(part)));
    if (decl.branches.empty()) grammar_err("pattern must have at least one branch");

    // <wildcard name="..."/>  (zero or more)
    while (sc.peek_open("wildcard")) {
        sc.open_tag("wildcard");
        decl.wildcard_decls.push_back(sc.read_attr("name"));
        sc.skip_ws();
        sc.consume("/>", 2);
    }

    // <template> <function>...</function> <input>@...</input> </template>
    sc.open_tag("template");
    sc.close_bracket();

    sc.open_tag("function");
    sc.close_bracket();
    decl.function = trim(sc.inner_text("function"));
    if (decl.function.empty()) grammar_err("<function> must name a verb");

    sc.open_tag("input");
    sc.close_bracket();
    std::string input_text = trim(sc.inner_text("input"));
    decl.input_capture = (!input_text.empty() && input_text[0] == '@')
        ? input_text.substr(1) : input_text;

    sc.close_tag("template");

    // <phase>...</phase>
    sc.open_tag("phase");
    sc.close_bracket();
    decl.phase = phase_from_str(trim(sc.inner_text("phase")));

    // <weights confidence="..." relevance="..." W="..." C="..." R="..."/>  (optional)
    if (sc.peek_open("weights")) {
        sc.open_tag("weights");
        if (auto v = sc.try_read_attr("confidence"))
            decl.confidence = std::stof(*v);
        if (auto v = sc.try_read_attr("relevance"))
            decl.relevance = std::stof(*v);
        if (auto v = sc.try_read_attr("W"))
            decl.weight_ref = TensorRefParser::parse(*v);
        if (auto v = sc.try_read_attr("C"))
            decl.confidence_ref = TensorRefParser::parse(*v);
        if (auto v = sc.try_read_attr("R"))
            decl.relevance_ref = TensorRefParser::parse(*v);
        sc.skip_ws();
        sc.consume("/>", 2);
    }

    // </micronaut>
    sc.close_tag("micronaut");

    // ── Semantic constraints ──────────────────────────────────────────────────
    // @input must name a capture present in every branch
    if (!decl.input_capture.empty()) {
        for (const auto& branch : decl.branches) {
            bool found = false;
            size_t star_idx = 0;
            for (const auto& term : branch.terms) {
                if (term.kind == PatternTerm::Kind::NamedCapture && term.text == decl.input_capture) {
                    found = true; break;
                }
                if (term.kind == PatternTerm::Kind::Star) {
                    std::string mapped = (star_idx < decl.wildcard_decls.size())
                        ? decl.wildcard_decls[star_idx] : "";
                    if (mapped == decl.input_capture) { found = true; break; }
                    ++star_idx;
                }
            }
            if (!found)
                grammar_err("@" + decl.input_capture +
                            " not available in all branches (required by <input>)");
        }
    }

    // confidence and relevance must be finite [0,1]
    if (decl.confidence < 0.0f || decl.confidence > 1.0f || !std::isfinite(decl.confidence))
        grammar_err("confidence must be in [0,1]");
    if (decl.relevance  < 0.0f || decl.relevance  > 1.0f || !std::isfinite(decl.relevance))
        grammar_err("relevance must be in [0,1]");

    return decl;
}

// ── MicronautGrammarCompiler::compile ────────────────────────────────────────

micronaut::MicronautEntry MicronautGrammarCompiler::compile(const MicronautGrammarDecl& decl) {
    micronaut::MicronautEntry e;
    e.id            = decl.id;
    e.description   = decl.function + " via grammar pattern";
    e.primary_phase = decl.phase;
    e.category      = "cognitive";
    e.confidence    = decl.confidence;
    e.static_weight = decl.relevance;
    e.active        = true;

    // governs + route_contract.tokens: all literal terms across all branches
    for (const auto& branch : decl.branches) {
        for (const auto& term : branch.terms) {
            if (term.kind == PatternTerm::Kind::Literal && !term.text.empty()) {
                e.governs.insert(term.text);
                e.route_contract.tokens.push_back(term.text);
            }
        }
    }

    // capabilities: key_lookup + the verb
    e.capabilities.push_back("key_lookup");
    e.capabilities.push_back(to_lower(decl.function));

    // aiml_patterns: one serialized pattern string per branch
    for (const auto& branch : decl.branches) {
        std::string pat;
        for (const auto& term : branch.terms) {
            if (!pat.empty()) pat += ' ';
            if      (term.kind == PatternTerm::Kind::Literal)     pat += term.text;
            else if (term.kind == PatternTerm::Kind::NamedCapture) pat += "*{" + term.text + "}";
            else                                                    pat += "*";
        }
        e.route_contract.aiml_patterns.push_back(std::move(pat));
    }

    // aiml_templates: function(@input_capture)
    e.route_contract.aiml_templates.push_back(
        decl.function + "(@" + decl.input_capture + ")");

    // fold: one FoldSpec for the declared phase
    micronaut::FoldSpec fold;
    fold.phase  = decl.phase;
    fold.op     = decl.function;
    fold.key    = decl.id;
    fold.weight = decl.relevance;
    e.folds.push_back(std::move(fold));

    // pattern_grammar: map each branch to a GlyphPattern so compiler-built
    // entries carry a structured grammar representation alongside aiml_patterns.
    if (!decl.branches.empty()) {
        e.pattern_grammar.declared          = true;
        e.pattern_grammar.selection         = "WCR";
        e.pattern_grammar.field_namespace   = to_lower(decl.id);
        e.pattern_grammar.shared_dictionary = true;
        e.pattern_grammar.local_weights     = true;
        const std::string fold_name = to_lower(decl.function);
        size_t branch_idx = 0;
        for (const auto& branch : decl.branches) {
            micronaut::GlyphPattern pat;
            pat.fold   = fold_name;
            pat.weight = decl.relevance;
            for (const auto& term : branch.terms) {
                if (term.kind == PatternTerm::Kind::Literal) {
                    pat.sequence.push_back(term.text);
                } else if (term.kind == PatternTerm::Kind::NamedCapture) {
                    pat.sequence.push_back("*");
                    if (pat.capture.empty()) pat.capture = term.text;
                } else {
                    pat.sequence.push_back("*");
                }
            }
            if (pat.sequence.empty()) { ++branch_idx; continue; }
            // Named wildcard delegations from wildcard_decls positional mapping
            if (pat.capture.empty() && branch_idx < decl.wildcard_decls.size())
                pat.capture = decl.wildcard_decls[branch_idx];
            e.pattern_grammar.patterns.push_back(std::move(pat));
            ++branch_idx;
        }
    }

    return e;
}

// ── MicronautGrammarCompiler::match ──────────────────────────────────────────

std::optional<MatchCaptures> MicronautGrammarCompiler::match(
    const MicronautGrammarDecl& decl,
    const std::string& input)
{
    const auto tokens = tokenize_ws(input);
    for (size_t i = 0; i < decl.branches.size(); ++i) {
        MatchCaptures caps;
        caps.branch_index = i;
        if (try_match_branch(decl.branches[i], tokens, decl.wildcard_decls, caps))
            return caps;
    }
    return std::nullopt;
}

// ── MicronautGrammarCompiler::execute ────────────────────────────────────────

ExecuteResult MicronautGrammarCompiler::execute(
    const ExecuteInput& input,
    const MicronautGrammarDecl& decl,
    const std::unordered_map<std::string, GrammarFn>& fn_registry)
{
    ExecuteResult result;

    auto caps = match(decl, input.text);
    if (!caps) {
        result.domain = ExecuteResult::Domain::None;
        return result;
    }
    result.captures = std::move(caps);

    // next address from the verb table
    auto na_it = kVerbNext.find(decl.function);
    if (na_it != kVerbNext.end())
        result.next_address.micronaut_id = na_it->second;

    // dispatch to registered function
    auto fn_it = fn_registry.find(decl.function);
    if (fn_it != fn_registry.end())
        return fn_it->second(input, *result.captures, decl);

    // infer domain from verb so Graph/Vector verbs get the correct type even when
    // no executor is registered
    static const std::unordered_set<std::string> kGraphVerbs{
        "TRAVERSE", "RELATE", "EXPAND", "NEIGHBOR"};
    static const std::unordered_set<std::string> kVectorVerbs{
        "RANK", "SCORE", "WCR", "WEIGHT"};

    if (kGraphVerbs.count(decl.function))
        result.domain = ExecuteResult::Domain::Graph;
    else if (kVectorVerbs.count(decl.function))
        result.domain = ExecuteResult::Domain::Vector;
    else
        result.domain = ExecuteResult::Domain::String;

    auto bind_it = result.captures->bindings.find(decl.input_capture);
    result.text = (bind_it != result.captures->bindings.end())
        ? bind_it->second
        : input.text;
    return result;
}

} // namespace khanary::io
