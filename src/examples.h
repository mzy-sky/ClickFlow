#pragma once

#include <string>
#include <vector>

#include "script.h"

namespace clickflow {

struct ExampleDocument {
    std::wstring fileName;
    ScriptDocument doc;
};

// Built-in example documents (sample blueprint, linear script, process-detect branch).
std::vector<ExampleDocument> MakeExampleDocuments();

// Writes all example .cfas files into `dir` (created if missing).
bool WriteExampleDocuments(const std::wstring& dir, std::wstring* error = nullptr);

}  // namespace clickflow
