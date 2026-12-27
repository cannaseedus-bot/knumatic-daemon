graph [
  id "knumatic.workflow.domain.v1"
  label "KNUMATIC Workflow Domain Topology"
  schema "knumatic.workflow/1"
  directed 1
  comment "Workflow domain: extends SAB C6 fold topology with workflow/agent/skill/bot execution nodes and guidance semantics (no therapy patterns). JSON-corpus sourced from knumatic-workflow.aiml.jsonl."

  binding_policy "external"
  execution_policy "host_authorized"
  topology_mutable 0

  // ── SAB C6 fold nodes (from sab-v1.gml) ────────────────────────────────
  node [ id 0 label "Pop"   kind "sab_fold" role "fold" phase 0.0     phase_tag "@Pop"   operator "fold.perceive"    xcfe_gate "xcfe_legal" state_ref "runtime.sab.semantic_graph[Pop]"   ]
  node [ id 1 label "Wo"    kind "sab_fold" role "fold" phase 0.3333  phase_tag "@Wo"    operator "fold.represent"   xcfe_gate "xcfe_legal" state_ref "runtime.sab.semantic_graph[Wo]"    ]
  node [ id 2 label "Yax"   kind "sab_fold" role "fold" phase 0.6667  phase_tag "@Yax"   operator "fold.plan"        xcfe_gate "xcfe_legal" state_ref "runtime.sab.semantic_graph[Yax]"   ]
  node [ id 3 label "Sek"   kind "sab_fold" role "fold" phase 1.0     phase_tag "@Sek"   operator "fold.transform"   xcfe_gate "xcfe_legal" state_ref "runtime.sab.semantic_graph[Sek]"   ]
  node [ id 4 label "Chen"  kind "sab_fold" role "fold" phase 1.3333  phase_tag "@Chen"  operator "fold.evaluate"    xcfe_gate "xcfe_legal" state_ref "runtime.sab.semantic_graph[Chen]"  ]
  node [ id 5 label "Xul"   kind "sab_fold" role "fold" phase 1.6667  phase_tag "@Xul"   operator "fold.consolidate" xcfe_gate "xcfe_legal" state_ref "runtime.sab.semantic_graph[Xul]"   ]

  // ── Workflow creation ───────────────────────────────────────────────────
  node [ id 10 label "workflow_create"  kind "workflow" op "WORKFLOW_CREATE"  phase_node 2  canvas_spec 1  description "Create workflow + emit canvas_spec — Yax (proposal)" ]
  node [ id 11 label "workflow_run"     kind "workflow" op "WORKFLOW_RUN"     phase_node 3                 description "Execute workflow chain — Sek (transform)"            ]
  node [ id 12 label "workflow_list"    kind "workflow" op "WORKFLOW_LIST"    phase_node 0                 description "List workflow catalog — Pop (survey)"                 ]

  // ── Agent operations ────────────────────────────────────────────────────
  node [ id 20 label "agent_create"     kind "agent"    op "AGENT_CREATE"     phase_node 2  canvas_spec 1  description "Create agent + emit canvas_spec — Yax (proposal)"    ]
  node [ id 21 label "agent_run"        kind "agent"    op "AGENT_RUN"        phase_node 3                 description "Run agent — Sek (dispatch)"                           ]
  node [ id 22 label "agent_list"       kind "agent"    op "AGENT_LIST"       phase_node 0                 description "List agents — Pop (survey)"                           ]

  // ── Skill operations ────────────────────────────────────────────────────
  node [ id 30 label "skill_create"     kind "skill"    op "SKILL_CREATE"     phase_node 2  description "Create skill — Yax (proposal)"  ]
  node [ id 31 label "skill_deploy"     kind "skill"    op "SKILL_DEPLOY"     phase_node 3  description "Deploy skill — Sek (commit)"    ]

  // ── Bot operations ──────────────────────────────────────────────────────
  node [ id 40 label "bot_create"       kind "bot"      op "BOT_CREATE"       phase_node 2  description "Compose bot — Yax (proposal)"  ]
  node [ id 41 label "bot_deploy"       kind "bot"      op "BOT_DEPLOY"       phase_node 3  description "Deploy bot — Sek (commit)"     ]

  // ── Grammar / JsonML ───────────────────────────────────────────────────
  node [ id 50 label "grammar_ref"      kind "grammar"  op "GRAMMAR"          phase_node 1  description "Grammar reference — Wo (gather)"        ]
  node [ id 51 label "jsonml_create"    kind "jsonml"   op "JSONML_CREATE"    phase_node 2  canvas_spec 1  description "Create JsonML DAG — Yax (proposal)" ]

  // ── C6 / research chains ───────────────────────────────────────────────
  node [ id 60 label "build_c6_chain"   kind "chain"    op "BUILD_C6_CHAIN"   phase_node 2  canvas_spec 1  description "Build C6 fold chain — Yax (proposal)"                ]
  node [ id 61 label "research_pipeline" kind "chain"   op "BUILD_RESEARCH_PIPELINE" phase_node 1 canvas_spec 1 description "Build research pipeline — Wo (gather)"           ]

  // ── Guidance (replaces therapy) ─────────────────────────────────────────
  // Guidance maps user state signals to C6 phases for navigation.
  // No therapeutic framing — C6-frame counseling only.
  node [ id 70 label "guidance"         kind "guidance" op "GUIDANCE"         phase_node 1  description "Map user signal to C6 phase — Wo (gather). Replaces therapy-style ELIZA." ]

  // ── SAB C6 fold cycle edges ─────────────────────────────────────────────
  edge [ source 0 target 1 label "perceive_to_represent"   verb "@related_to" gate "xcfe_legal" dispatch "host_authorized" ]
  edge [ source 1 target 2 label "represent_to_plan"       verb "@related_to" gate "xcfe_legal" dispatch "host_authorized" ]
  edge [ source 2 target 3 label "plan_to_transform"       verb "@related_to" gate "xcfe_legal" dispatch "host_authorized" ]
  edge [ source 3 target 4 label "transform_to_evaluate"   verb "@related_to" gate "xcfe_legal" dispatch "host_authorized" ]
  edge [ source 4 target 5 label "evaluate_to_consolidate" verb "@related_to" gate "xcfe_legal" dispatch "host_authorized" ]
  edge [ source 5 target 0 label "consolidate_to_perceive" verb "@related_to" gate "xcfe_legal" dispatch "host_authorized" ]

  // ── Op → SAB phase bindings ─────────────────────────────────────────────
  edge [ source 10 target 2 label "workflow_create → Yax"    kind "op_feed" note "proposal phase" ]
  edge [ source 11 target 3 label "workflow_run → Sek"       kind "op_feed" note "transform phase" ]
  edge [ source 12 target 0 label "workflow_list → Pop"      kind "op_feed" note "survey phase" ]
  edge [ source 20 target 2 label "agent_create → Yax"       kind "op_feed" note "proposal phase" ]
  edge [ source 21 target 3 label "agent_run → Sek"          kind "op_feed" note "dispatch phase" ]
  edge [ source 22 target 0 label "agent_list → Pop"         kind "op_feed" note "survey phase" ]
  edge [ source 30 target 2 label "skill_create → Yax"       kind "op_feed" note "proposal phase" ]
  edge [ source 31 target 3 label "skill_deploy → Sek"       kind "op_feed" note "commit phase" ]
  edge [ source 40 target 2 label "bot_create → Yax"         kind "op_feed" note "proposal phase" ]
  edge [ source 41 target 3 label "bot_deploy → Sek"         kind "op_feed" note "commit phase" ]
  edge [ source 50 target 1 label "grammar_ref → Wo"         kind "op_feed" note "gather phase" ]
  edge [ source 51 target 2 label "jsonml_create → Yax"      kind "op_feed" note "proposal phase" ]
  edge [ source 60 target 2 label "c6_chain → Yax"           kind "op_feed" note "proposal phase" ]
  edge [ source 61 target 1 label "research → Wo"            kind "op_feed" note "gather phase" ]
  edge [ source 70 target 1 label "guidance → Wo"            kind "op_feed" note "guidance at gather phase" ]
]
