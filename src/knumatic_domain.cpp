#include "knumatic_domain.h"
#include <vector>

namespace knumatic {

// ── Helpers ───────────────────────────────────────────────────────────────

static kuhl::Rule kw(std::string key, int rank, std::string pattern,
                     std::vector<std::string> reassembly, bool cycle = true) {
    kuhl::Rule r;
    r.key      = std::move(key);
    r.kind     = kuhl::RuleKind::Keyword;
    r.rank     = rank;
    r.pattern  = std::move(pattern);
    r.reassembly = std::move(reassembly);
    r.cycle    = cycle;
    return r;
}

static kuhl::Rule xnone(std::vector<std::string> reassembly) {
    kuhl::Rule r;
    r.key      = "XNONE";
    r.kind     = kuhl::RuleKind::XNone;
    r.rank     = 0;
    r.reassembly = std::move(reassembly);
    r.cycle    = true;
    return r;
}

// ── Domain manifest ───────────────────────────────────────────────────────

kuhl::DomainManifest make_workflow_domain() {
    kuhl::DomainManifest d;
    d.schema    = "kuhul.domain-manifest.v1";
    d.domain    = "knumatic.workflow";
    d.authority = "knumatic.daemon.v1";

    // Greeting messages
    d.initials = {
        "KNUMATIC Workflow Daemon ready. Build an agent, deploy a skill, or run a workflow.",
        "KNUMATIC ready. What would you like to create?",
    };
    d.finals = {
        "Session closed. Daemon remains running on port 9032.",
    };
    d.quits = { "quit", "exit", "bye", "shutdown", "stop" };

    // Pre-substitutions (normalize input before pattern matching)
    d.pre = {
        { "knumatic", "KNUMATIC" },
        { "daemon",   "DAEMON"   },
        { "canvas",   "CANVAS"   },
        { "workflow", "WORKFLOW" },
        { "agent",    "AGENT"    },
        { "skill",    "SKILL"    },
        { "bot",      "BOT"      },
        { "mcp",      "MCP"      },
        { "grammar",  "GRAMMAR"  },
        { "sim",      "SIMULATION" },
    };

    // Synonym groups
    d.synonyms = {
        { "create",  { "build", "make", "new", "add", "define", "compose", "write" } },
        { "deploy",  { "publish", "register", "install", "launch", "start" } },
        { "run",     { "execute", "trigger", "fire", "invoke", "call" } },
        { "show",    { "list", "display", "print", "get", "fetch", "view" } },
        { "remove",  { "delete", "destroy", "uninstall", "drop" } },
        { "status",  { "health", "ping", "check", "alive", "running" } },
        { "help",    { "assist", "guide", "explain", "what", "how", "docs" } },
    };

    d.rules = {

        // ── System / daemon ───────────────────────────────────────────────

        kw("STATUS", 100, "* status *", {
            "DAEMON: online on port 9032. ADVISOR: port 9035. MCP: mcp.kuhul.dev/mcp.",
            "Checking system status: Daemon 9032, Advisor 9035, MCP gateway connected.",
        }),
        kw("STATUS", 100, "* DAEMON *", {
            "KNUMATIC Daemon v0.2.0 online. XCFE router active. KUHUL C6 phase engine running.",
        }),
        kw("PING", 90, "ping *", {
            "Daemon alive. Port 9032. Use --http to start the HTTP API.",
        }),
        kw("VERSION", 90, "* version *", {
            "KNUMATIC Workflow Daemon v0.2.0. Engine: GeneralizedEngine / KUHUL C6 / XCFE.",
        }),
        kw("HELP", 80, "help *", {
            "Commands: create agent, deploy skill, run workflow, build bot, show grammar, canvas, status.",
            "I understand: agents, skills, workflows, bots, canvas, grammar, MCP, simulation.",
        }),
        kw("HELP", 80, "* help", {
            "Available: agents, skills, workflows, bots, grammar, canvas, simulation, status.",
        }),

        // ── Agent creation ────────────────────────────────────────────────

        kw("AGENT_CREATE", 200, "create AGENT *", {
            "Creating agent '1'. Define its skills and routing phase (Pop/Wo/Yax/Sek/Chen/Xul).",
            "New agent '1' queued. What phase should it operate in?",
        }),
        kw("AGENT_CREATE", 200, "create * AGENT", {
            "Agent '1' scaffold started. Specify skills, then deploy to the XCFE router.",
        }),
        kw("AGENT_CREATE", 200, "build AGENT * for *", {
            "Building agent '1' for '2'. Routing through XCFE → KUHUL grammar → canvas.",
        }),
        kw("AGENT_CREATE", 200, "new AGENT *", {
            "New agent '1' initializing. XCFE admission pending — supply a capability manifest.",
        }),
        kw("AGENT_LIST", 150, "show * AGENT *", {
            "Fetching agent catalog from MCP registry...",
            "Agent list: query the XCFE router for registered agent IDs.",
        }),
        kw("AGENT_RUN", 180, "run AGENT *", {
            "Dispatching agent '1' via XCFE gate. Awaiting KUHUL phase admission.",
        }),
        kw("AGENT_RUN", 180, "execute AGENT *", {
            "Agent '1' execution routed to XCFE. Phase: Yax (proposal). Result pending.",
        }),

        // ── Skill management ──────────────────────────────────────────────

        kw("SKILL_DEPLOY", 200, "deploy SKILL *", {
            "Deploying skill '1' to MCP registry at mcp.kuhul.dev/mcp.",
            "Skill '1' publish queued. XCFE admission required before route is live.",
        }),
        kw("SKILL_DEPLOY", 200, "publish SKILL *", {
            "Publishing skill '1'. Route will be accessible as an MCP tool after XCFE clears.",
        }),
        kw("SKILL_DEPLOY", 200, "register SKILL *", {
            "Registering skill '1' in the local skill registry. Port 7620 route created.",
        }),
        kw("SKILL_CREATE", 190, "create SKILL *", {
            "Scaffolding skill '1'. Define its input schema, output schema, and phase constraint.",
        }),
        kw("SKILL_LIST", 150, "show * SKILL *", {
            "Skill registry: query /api/skills on the local studio at localhost:7620.",
        }),

        // ── Workflow operations ───────────────────────────────────────────

        kw("WORKFLOW_RUN", 200, "run WORKFLOW *", {
            "Running workflow '1'. Dispatching through the Basher chain executor.",
            "Workflow '1' executing. Each agent step reports back to the canvas.",
        }),
        kw("WORKFLOW_RUN", 200, "execute WORKFLOW *", {
            "Workflow '1' dispatched. XCFE gates each step — results stream back via JROM.",
        }),
        kw("WORKFLOW_CREATE", 190, "create WORKFLOW *", {
            "Creating workflow '1' in the canvas. Add agents to the chain, then save.",
        }),
        kw("WORKFLOW_CREATE", 190, "build WORKFLOW *", {
            "New workflow '1'. Open the canvas at localhost:7620/WorkflowCanvas to wire agents.",
        }),
        kw("WORKFLOW_LIST", 150, "show * WORKFLOW *", {
            "Fetching workflow catalog from the Basher registry...",
        }),

        // ── Bot composition ───────────────────────────────────────────────

        kw("BOT_CREATE", 200, "create BOT *", {
            "Composing bot '1'. Select a Basher workflow and publish as a profile bot.",
        }),
        kw("BOT_CREATE", 200, "build BOT *", {
            "Bot '1' scaffold started. Assign a workflow chain and set the publish target.",
        }),
        kw("BOT_DEPLOY", 190, "deploy BOT *", {
            "Deploying bot '1' to the KNUMATIC bot catalog via the studio.",
        }),
        kw("BOT_LIST", 150, "show * BOT *", {
            "Bot catalog: query /api/bots on the studio at localhost:7620.",
        }),

        // ── Workflow Canvas ───────────────────────────────────────────────

        kw("CANVAS", 180, "* CANVAS *", {
            "Workflow Canvas is at localhost:7620/WorkflowCanvas. Use the Studio tab to manage local agents.",
            "Open the canvas to drag, connect, and save your Basher chain.",
        }),
        kw("CANVAS", 180, "open CANVAS", {
            "Navigate to localhost:7620/WorkflowCanvas in your browser.",
        }),
        kw("CANVAS_LAYOUT", 160, "canvas * WORKFLOW *", {
            "Canvas layout for workflow '2'. Open at localhost:7620/WorkflowCanvas and select it from the sidebar.",
        }),

        // ── Grammar reference ─────────────────────────────────────────────

        kw("GRAMMAR", 180, "show GRAMMAR *", {
            "GRAMMAR for '1': query the Grammar tab in the Workflow Canvas, or the MicronautReference component.",
        }),
        kw("GRAMMAR", 180, "* GRAMMAR for *", {
            "GRAMMAR reference for '2': use the Grammar tab at localhost:7620/WorkflowCanvas?tab=grammar.",
        }),
        kw("GRAMMAR_WHAT", 160, "what is * GRAMMAR", {
            "KNUMATIC grammar maps intents to micronaut routes via XCFE. The '1' grammar defines patterns, phases, and WCR scores.",
        }),
        kw("GRAMMAR_PHASE", 160, "* phase *", {
            "KUHUL C6 phases: Pop (observe) → Wo (gather) → Yax (propose) → Sek (apply) → Chen (verify) → Xul (commit).",
        }),

        // ── MCP / connections ─────────────────────────────────────────────

        kw("MCP", 180, "* MCP *", {
            "MCP gateway: mcp.kuhul.dev/mcp. The studio proxies via /mcp. Tools: skills/list, agents/list, bots/list.",
            "MCP is online. Use the Studio's Settings tab to configure your API token.",
        }),
        kw("MCP_CONNECT", 180, "connect to *", {
            "Connecting '1'... check that the KNUMATIC Daemon is running on port 9032.",
        }),
        kw("MCP_STATUS", 160, "* connection *", {
            "Daemon: port 9032. Advisor: port 9035. MCP: mcp.kuhul.dev/mcp. Studio: localhost:7620.",
        }),

        // ── KUHUL / XCFE ──────────────────────────────────────────────────

        kw("KUHUL", 170, "* KUHUL *", {
            "KUHUL is the C6 phase-based execution contract layer. Six phases: Pop/Wo/Yax/Sek/Chen/Xul at π/3 intervals.",
        }),
        kw("XCFE", 170, "* XCFE *", {
            "XCFE is the authority router — it gates admission, verification, and closure for all state mutations.",
        }),
        kw("XCFE_ADMIT", 160, "admit *", {
            "XCFE admission for '1': proposal queued at Yax phase. Awaiting verification.",
        }),

        // ── Simulation ────────────────────────────────────────────────────

        kw("SIM", 180, "* SIMULATION *", {
            "GAMESIM-SCORING-ENGINE-01: dispatch via executeBatch({ lanes, masterSeed, matchupManifest }).",
            "Simulation engine online. Run via the GameDay tab or via the XCFE batch route.",
        }),
        kw("SIM_RUN", 180, "run SIMULATION *", {
            "Dispatching '1' simulation. 300 lanes, XCFE batch gate, deriveCompetitiveFromRecord.",
        }),
        kw("GAMEDAY", 170, "* gameday *", {
            "GameDay is at /GameDay. Parlay predictor is at /GameDay?tab=parlay.",
        }),

        // ── JsonML ────────────────────────────────────────────────────────

        kw("JSONML", 190, "* JsonML *", {
            R"(JsonML DAG: ["graph",{"id":"1"},["node",{"id":"a","label":"1"}],["edge",{"from":"a","to":"b"}]])",
            "JsonML represents the relational graph as nested arrays. ["tag",{attrs},children...] — same as JsonML spec.",
        }),
        kw("JSONML_CREATE", 185, "create JsonML *", {
            R"(["knumatic",{"domain":"workflow"},["agent",{"id":"1","phase":"Yax"}],["skill",{"id":"default"}]])",
            R"(JsonML scaffold for '1': ["agent",{"id":"1","phase":"Yax","xcfe":"pending"},["skill",{"route":"@create"}]])",
        }),
        kw("JSONML_RENDER", 185, "render * JsonML", {
            R"(Rendering '1' as JsonML DAG → canvas node → XCFE router. Phase: Pop.)",
            R"(["canvas",{"workflow":"1"},["node",{"bot":"1","phase":"Pop"}],["edge",{"from":"1","to":"2"}]])",
        }),
        kw("JSONML_GRAMMAR", 185, "* JsonML grammar *", {
            R"(JsonML grammar node: ["grammar",{"domain":"knumatic.workflow","version":"v1"},["rule",{"key":"AGENT_CREATE","rank":"200"}]])",
            "JsonML grammar binds pattern keys to XCFE phases. Each rule is a JsonML node with key, rank, and reassembly children.",
        }),
        kw("JSONML_PHASE", 180, "JsonML * phase *", {
            R"(["phase",{"name":"Yax","angle":"2π/3","arc_to_sek":"-0.5"},["proposal",{"id":"1","status":"queued"}]])",
        }),
        kw("JSONML_BOT", 180, "JsonML * bot *", {
            R"(["bot",{"id":"1","source":"custom","phase":"Sek"},["skill",{"id":"s1","route":"@deploy"}],["workflow",{"id":"w1"}]])",
        }),
        kw("JSONML_AGENT", 180, "JsonML * agent *", {
            R"(["agent",{"id":"1","domain":"knumatic.workflow","xcfe":"admission_pending"},["input",{"type":"chat"}],["output",{"type":"jsonml"}]])",
        }),

        // ── XNONE fallback ────────────────────────────────────────────────

        xnone({
            "No KNUMATIC pattern matched. Try: create agent, deploy skill, run workflow, build bot, canvas, grammar, JsonML, status.",
            "That input didn't route. What are you building? Agents, skills, workflows, bots, or grammar?",
            R"(["xnone",{"input":"1","suggestion":"create agent | deploy skill | run workflow | canvas | status"}])",
        }),
    };

    return d;
}

} // namespace knumatic
