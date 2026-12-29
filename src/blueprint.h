#pragma once

#include <windows.h>

#include <functional>
#include <map>
#include <string>

#include "script.h"

namespace clickflow {

struct BlueprintProgress {
    int round = 1;
    int nodeId = 0;
};

// Runtime variables and broadcast signals of one blueprint run. Signals and
// variables persist across rounds until the run ends.
struct BlueprintState {
    std::map<std::wstring, long long> variables;
    std::map<std::wstring, int> signalCounts;
    std::map<std::wstring, std::wstring> signalPayloads;
};

// Evaluates a Condition node (true -> port 0, false -> port 1).
bool EvaluateCondition(const BlueprintNode& node, const BlueprintState& state);
// Evaluates a StateDetect node (true -> port 0, false -> port 1).
bool EvaluateStateDetect(const BlueprintNode& node);
// Evaluates a KeyDown condition ("Shift", "Ctrl+C", "F9", ...).
bool IsKeyComboDown(const std::wstring& keyText);

// Runs the graph `settings.loopCount` rounds (0 = until stopped). Each round
// starts at the Start node and follows execution wires according to branch
// results. `onProgress` is invoked before every node visit. `finalState` (if
// provided) receives variables and signals after the run.
ExecResult RunBlueprint(const BlueprintGraph& graph, const LoopSettings& settings, HANDLE stopEvent,
                        const std::function<void(const BlueprintProgress&)>& onProgress,
                        std::wstring* error = nullptr, BlueprintState* finalState = nullptr);

}  // namespace clickflow
