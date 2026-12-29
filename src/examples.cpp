#include "examples.h"

#include <windows.h>

#include "cfas.h"
#include "config.h"
#include "i18n.h"

namespace clickflow {

std::vector<ExampleDocument> MakeExampleDocuments() {
    std::vector<ExampleDocument> docs;
    const AppPreferences prefs = MakeDefaultPreferences();

    // 1. Rule blueprint: variables, condition branch, broadcast / wait, state detection.
    docs.push_back(ExampleDocument{L"示例蓝图.cfas", MakeSampleBlueprint(prefs)});

    // 2. Linear script: click-free demo that types a line of text twice.
    {
        ScriptDocument script = MakeDefaultDocument(ScriptKind::Script, prefs);
        script.name = Tr(L"示例顺序脚本");
        script.loopCount = 2;
        script.loopIntervalMs = 500;
        script.startDelaySec = 2;
        script.minimizeOnStart = false;

        Step delay;
        delay.type = StepType::Delay;
        delay.durationMs = 300;
        delay.waitAfterMs = 0;
        script.steps.push_back(delay);

        Step selectAll;
        selectAll.type = StepType::KeyPress;
        selectAll.key = L"Ctrl+A";
        selectAll.waitAfterMs = 100;
        script.steps.push_back(selectAll);

        Step typeText;
        typeText.type = StepType::TextInput;
        typeText.text = L"Hello ClickFlow · 你好，蓝图！";
        typeText.waitAfterMs = 150;
        script.steps.push_back(typeText);

        Step pause;
        pause.type = StepType::Delay;
        pause.durationMs = 200;
        pause.waitAfterMs = 0;
        script.steps.push_back(pause);

        docs.push_back(ExampleDocument{L"示例顺序脚本.cfas", script});
    }

    // 3. A compact branching blueprint: checks whether Notepad is running and
    //    either types a reminder or waits briefly.
    {
        ScriptDocument branch = MakeDefaultDocument(ScriptKind::Blueprint, prefs);
        branch.name = Tr(L"进程检测示例");
        branch.loopCount = 0;
        branch.loopIntervalMs = 1000;
        branch.startDelaySec = 2;
        branch.minimizeOnStart = true;
        BlueprintGraph& g = branch.graph;
        g.nodes.clear();
        g.links.clear();
        g.nodes.push_back(MakeNode(NodeType::Start, 1, 40, 180));

        BlueprintNode detect = MakeNode(NodeType::StateDetect, 2, 300, 180);
        detect.detectKind = DetectKind::ProcessRunning;
        detect.detText = L"notepad";
        g.nodes.push_back(detect);

        BlueprintNode broadcast = MakeNode(NodeType::Broadcast, 3, 580, 90);
        broadcast.sigName = Tr(L"记事本已打开");
        broadcast.sigPayload = Tr(L"检测到 notepad.exe");
        g.nodes.push_back(broadcast);

        BlueprintNode waitNode = MakeNode(NodeType::WaitBroadcast, 4, 580, 290);
        waitNode.sigName = Tr(L"记事本已打开");
        waitNode.sigTimeoutMs = 800;
        waitNode.sigLatch = true;
        g.nodes.push_back(waitNode);

        BlueprintNode typeNote = MakeNode(NodeType::Action, 5, 860, 90);
        typeNote.action.type = StepType::TextInput;
        typeNote.action.text = Tr(L"提醒：请记得保存记事本");
        typeNote.action.waitAfterMs = 0;
        g.nodes.push_back(typeNote);

        BlueprintNode idle = MakeNode(NodeType::Action, 6, 860, 250);
        idle.action.type = StepType::Delay;
        idle.action.durationMs = 400;
        idle.action.waitAfterMs = 0;
        g.nodes.push_back(idle);

        g.nodes.push_back(MakeNode(NodeType::End, 7, 1140, 90));
        g.nodes.push_back(MakeNode(NodeType::End, 8, 1140, 300));

        AddOrReplaceLink(g, 1, 0, 2);
        AddOrReplaceLink(g, 2, 0, 3);
        AddOrReplaceLink(g, 2, 1, 4);
        AddOrReplaceLink(g, 3, 0, 5);
        AddOrReplaceLink(g, 5, 0, 7);
        AddOrReplaceLink(g, 4, 0, 7);
        AddOrReplaceLink(g, 4, 1, 6);
        AddOrReplaceLink(g, 6, 0, 8);
        docs.push_back(ExampleDocument{L"进程检测示例.cfas", branch});
    }
    return docs;
}

bool WriteExampleDocuments(const std::wstring& dir, std::wstring* error) {
    if (!dir.empty()) {
        CreateDirectoryW(dir.c_str(), nullptr);
    }
    bool ok = true;
    for (const ExampleDocument& example : MakeExampleDocuments()) {
        const std::wstring path = dir.empty() ? example.fileName : dir + L"\\" + example.fileName;
        std::wstring saveError;
        if (!SaveDocumentFile(path, example.doc, &saveError)) {
            if (error != nullptr && error->empty()) {
                *error = saveError;
            }
            ok = false;
        }
    }
    return ok;
}

}  // namespace clickflow
