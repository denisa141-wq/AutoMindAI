#pragma once

#include "ai/agent_orchestrator.hpp"

#include <memory>

namespace automind::ai {

// Creates the first built-in specialist. It performs local, read-only SAE DTC
// decoding only; it does not connect to a vehicle or issue diagnostic commands.
std::shared_ptr<IAgent> create_diagnostics_agent();

} // namespace automind::ai
