// Writes the example .cfas documents shipped in examples/.
// Usage: ClickFlowMakeExamples.exe <output-directory>
#include <windows.h>

#include <cstdio>
#include <string>

#include "examples.h"
#include "i18n.h"

int wmain(int argc, wchar_t** argv) {
    // Examples are shipped with Chinese document names regardless of the host UI language.
    clickflow::SetLanguage(clickflow::Language::ZhCN);
    const std::wstring dir = argc > 1 ? argv[1] : L"examples";
    std::wstring error;
    if (!clickflow::WriteExampleDocuments(dir, &error)) {
        std::fwprintf(stderr, L"failed to write examples: %ls\n", error.c_str());
        return 1;
    }
    std::wprintf(L"wrote %d examples to %ls\n", static_cast<int>(clickflow::MakeExampleDocuments().size()), dir.c_str());
    return 0;
}
