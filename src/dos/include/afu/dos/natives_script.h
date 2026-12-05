// SPDX-License-Identifier: GPL-3.0-or-later
// Script-layer ports connected to the running game (see natives_script.cpp).
#pragma once
#include <cstdint>

#include "afu/dos/shadow.h"

namespace afu::dos {

uint64_t native_evaluate_condition(NativeCall& c);  // EvaluateCondition 0xa5939
uint64_t native_exec_beam_down(NativeCall& c);      // ExecBeamDown 0xa49bb
uint64_t native_exec_trigger(NativeCall& c);        // ExecTrigger 0xa4a86
uint64_t native_exec_planet(NativeCall& c);         // ExecPlanet 0xa5047
uint64_t native_exec_encounter(NativeCall& c);      // ExecEncounter 0xa50a6 (takes no arguments)

}  // namespace afu::dos
