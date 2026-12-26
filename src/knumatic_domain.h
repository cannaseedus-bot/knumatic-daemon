#pragma once
#include "eliza.h"

namespace knumatic {

// Returns the KNUMATIC Workflow Domain manifest for the GeneralizedEngine.
// This replaces the ELIZA DOCTOR script with patterns tuned to agent creation,
// skill deployment, workflow composition, bot publishing, and grammar queries.
kuhl::DomainManifest make_workflow_domain();

} // namespace knumatic
