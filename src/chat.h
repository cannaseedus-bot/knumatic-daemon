#pragma once
#include "common.h"

namespace micronaut {

MicronautResult chat_execute(const MicronautOp& op);
std::string chat_session_log_path();

} // namespace micronaut
