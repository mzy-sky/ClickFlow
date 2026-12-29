#include "app.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "i18n.h"
#include "ui_paint.h"

namespace clickflow {

using namespace paint;

namespace {

constexpr wchar_t kCanvasClass[] = L"ClickFlowBlueprintCanvas";
constexpr float kGridSize = 20.0f;
constexpr float kMinZoom = 0.35f;
constexpr float kMaxZoom = 2.5f;

Gdiplus::Color NodeAccentColor(NodeType type) {
    switch (type) {
        case NodeType::Start:
            return Gdiplus::Color(0x10, 0xB9, 0x81);
        case NodeType::Action:
            return Gdiplus::Color(0x25, 0x63, 0xEB);
        case NodeType::Condition:
            return Gdiplus::Color(0xD9, 0x77, 0x06);
        case NodeType::StateDetect:
            return Gdiplus::Color(0x7C, 0x3A, 0xED);
        case NodeType::Broadcast:
            return Gdiplus::Color(0xDB, 0x27, 0x77);
        case NodeType::WaitBroadcast:
            return Gdiplus::Color(0x0D, 0x94, 0x88);
        case NodeType::SetVariable:
            return Gdiplus::Color(0x4F, 0x46, 0xE5);
        case NodeType::End:
        default:
            return Gdiplus::Color(0x64, 0x74, 0x8B);
    }
}

void AddTopRoundedPath(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float radius) {
    if (w <= 0.0f || h <= 0.0f) {
        return;
    }
    float r = radius;
    if (r > h) {
        r = h;
    }
    if (r > w / 2.0f) {
        r = w / 2.0f;
    }
    if (r <= 0.01f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    const float d = r * 2.0f;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddLine(x + w, y + r, x + w, y + h);
    path.AddLine(x + w, y + h, x, y + h);
    path.CloseFigure();
}

int ParseClampedInt(const std::wstring& text, int lo, int hi, int fallback) {
    int value = 0;
    if (!TryParseInt(text, value)) {
        return fallback;
    }
    return ClampInt(value, lo, hi);
}

std::wstring TruncateText(std::wstring text, size_t limit) {
    if (text.size() > limit) {
        text.resize(limit);
    }
    return text;
}

}  // namespace

// ===========================================================================
// Controls
// ===========================================================================
void App::CreateBlueprintControls() {
    static bool canvasRegistered = false;
    if (!canvasRegistered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = CanvasWndProc;
        wc.hInstance = instance_;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kCanvasClass;
        if (RegisterClassExW(&wc) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS) {
            canvasRegistered = true;
        }
    }
    canvas_ = CreateWindowExW(0, kCanvasClass, L"", WS_CHILD | WS_TABSTOP | WS_CLIPCHILDREN, 0, 0, 10, 10, hwnd_,
                              reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_CANVAS)), instance_, this);

    for (int i = 0; i < 5; ++i) {
        inspEdits_[i] = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 10, 10, hwnd_,
                                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_INSP_EDIT_BASE + i)),
                                        instance_, nullptr);
        if (inspEdits_[i] != nullptr) {
            SendMessageW(inspEdits_[i], EM_SETLIMITTEXT, static_cast<WPARAM>(160), 0);
            SendMessageW(inspEdits_[i], EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(0, 0));
        }
    }
    for (int i = 0; i < 2; ++i) {
        inspChoices_[i] = ui::CreateButton(hwnd_, ID_INSP_CHOICE_BASE + i, L"", RECT{0, 0, 10, 10},
                                           ui::ButtonKind::Secondary, ui::ButtonIcon::ChevronDown, gdiBody_);
    }
    inspCheck_ = ui::CreateCheck(hwnd_, ID_INSP_CHECK, Tr(L"之前已广播过则直接通过"), RECT{0, 0, 10, 10}, false, gdiBody_);
    inspPick_ = ui::CreateButton(hwnd_, ID_INSP_PICK, Tr(L"拾取当前鼠标坐标"), RECT{0, 0, 10, 10},
                                 ui::ButtonKind::Secondary, ui::ButtonIcon::None, gdiBold_);
}

void App::LayoutBlueprintView() {
    if (canvas_ == nullptr) {
        return;
    }
    const RECT card = Px(m_.canvasCard);
    const int w = std::max(1, static_cast<int>(card.right - card.left));
    const int h = std::max(1, static_cast<int>(card.bottom - card.top));
    MoveWindow(canvas_, card.left, card.top, w, h, TRUE);
    const int radius = std::max(6, S(20));
    HRGN rgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, radius, radius);
    if (rgn != nullptr) {
        if (SetWindowRgn(canvas_, rgn, TRUE) == 0) {
            DeleteObject(rgn);
        }
    }
    LayoutInspectorFields();
}

void App::LayoutInspectorFields() {
    if (hwnd_ == nullptr) {
        return;
    }
    auto show = [](HWND child, bool visible) {
        if (child != nullptr) {
            ShowWindow(child, visible ? SW_SHOWNA : SW_HIDE);
        }
    };
    for (HWND edit : inspEdits_) {
        show(edit, false);
    }
    for (HWND choice : inspChoices_) {
        show(choice, false);
    }
    show(inspCheck_, false);
    show(inspPick_, false);

    const int ix = m_.inspectorCard.left + 16;
    const int iw = (m_.inspectorCard.right - m_.inspectorCard.left) - 32;
    int y = m_.inspectorCard.top + 142;
    for (InspectorField& f : inspectorFields_) {
        f.labelRect = RECT{ix, y, ix + iw, y + 16};
        if (f.kind == InspKind::Check) {
            f.controlRect = RECT{ix, y + 18, ix + iw, y + 42};
            y += 50;
        } else if (f.kind == InspKind::Pick) {
            f.controlRect = RECT{ix, y + 18, ix + iw, y + 46};
            y += 54;
        } else {
            f.controlRect = RECT{ix, y + 18, ix + iw, y + 48};
            y += 56;
        }
        if (f.control == nullptr) {
            continue;
        }
        const RECT r = Px(f.controlRect);
        if (f.kind == InspKind::Edit) {
            const int padX = S(10);
            const int padY = S(5);
            MoveWindow(f.control, r.left + padX, r.top + padY,
                       std::max(8, static_cast<int>(r.right - r.left) - 2 * padX),
                       std::max(8, static_cast<int>(r.bottom - r.top) - 2 * padY), TRUE);
        } else {
            MoveWindow(f.control, r.left, r.top, std::max(1, static_cast<int>(r.right - r.left)),
                       std::max(1, static_cast<int>(r.bottom - r.top)), TRUE);
        }
        show(f.control, true);
    }
}

// ===========================================================================
// Inspector
// ===========================================================================
BlueprintNode* App::SelectedNode() {
    if (!IsBlueprintMode() || selectedNodeId_ < 0) {
        return nullptr;
    }
    return FindNode(doc_.graph, selectedNodeId_);
}

const BlueprintNode* App::SelectedNode() const {
    if (!IsBlueprintMode() || selectedNodeId_ < 0) {
        return nullptr;
    }
    return FindNode(doc_.graph, selectedNodeId_);
}

const App::InspectorField* App::FindInspectorField(InspField field) const {
    for (const InspectorField& f : inspectorFields_) {
        if (f.field == field) {
            return &f;
        }
    }
    return nullptr;
}

const App::InspectorField* App::FindInspectorFieldByControl(HWND control) const {
    if (control == nullptr) {
        return nullptr;
    }
    for (const InspectorField& f : inspectorFields_) {
        if (f.control == control) {
            return &f;
        }
    }
    return nullptr;
}

std::wstring App::InspectorFieldText(const BlueprintNode& node, InspField field) const {
    switch (field) {
        case InspField::ActionX:
            return std::to_wstring(node.action.x);
        case InspField::ActionY:
            return std::to_wstring(node.action.y);
        case InspField::ActionKey:
            return node.action.key;
        case InspField::ActionText:
            return node.action.text;
        case InspField::ActionDuration:
            return std::to_wstring(node.action.durationMs);
        case InspField::ActionWait:
            return std::to_wstring(node.action.waitAfterMs);
        case InspField::CondVar:
            return node.condVar;
        case InspField::CondValue:
            return std::to_wstring(node.condValue);
        case InspField::CondTimeStart:
            return node.condTimeStart;
        case InspField::CondTimeEnd:
            return node.condTimeEnd;
        case InspField::CondSignal:
            return node.condSignal;
        case InspField::CondKey:
            return node.condKey;
        case InspField::CondX1:
            return std::to_wstring(node.condX1);
        case InspField::CondY1:
            return std::to_wstring(node.condY1);
        case InspField::CondX2:
            return std::to_wstring(node.condX2);
        case InspField::CondY2:
            return std::to_wstring(node.condY2);
        case InspField::DetX:
            return std::to_wstring(node.detX);
        case InspField::DetY:
            return std::to_wstring(node.detY);
        case InspField::DetColor:
            return node.detColor;
        case InspField::DetTol:
            return std::to_wstring(node.detTolerance);
        case InspField::DetText:
            return node.detText;
        case InspField::SigName:
            return node.sigName;
        case InspField::SigPayload:
            return node.sigPayload;
        case InspField::SigTimeout:
            return std::to_wstring(node.sigTimeoutMs);
        case InspField::VarName:
            return node.varName;
        case InspField::VarValue:
            return std::to_wstring(node.varValue);
        default:
            return L"";
    }
}

std::wstring App::InspectorChoiceText(const BlueprintNode& node, InspField field) const {
    switch (field) {
        case InspField::ActionType:
            return StepTypeName(node.action.type);
        case InspField::CondKind:
            return ConditionKindName(node.condKind);
        case InspField::CondOp:
            return CompareOpName(node.condOp);
        case InspField::DetKind:
            return DetectKindName(node.detectKind);
        case InspField::VarOp:
            return VarOpName(node.varOp);
        default:
            return L"";
    }
}

std::vector<int> App::InspectorChoiceOptions(InspField field) const {
    std::vector<int> options;
    switch (field) {
        case InspField::ActionType:
            for (int i = 0; i < kStepTypeCount; ++i) {
                options.push_back(i);
            }
            break;
        case InspField::CondKind:
            for (int i = 0; i < kConditionKindCount; ++i) {
                options.push_back(i);
            }
            break;
        case InspField::CondOp:
            for (int i = 0; i < kCompareOpCount; ++i) {
                options.push_back(i);
            }
            break;
        case InspField::DetKind:
            for (int i = 0; i < kDetectKindCount; ++i) {
                options.push_back(i);
            }
            break;
        case InspField::VarOp:
            for (int i = 0; i < kVarOpCount; ++i) {
                options.push_back(i);
            }
            break;
        default:
            break;
    }
    return options;
}

std::wstring App::InspectorChoiceOptionLabel(InspField field, int value) const {
    switch (field) {
        case InspField::ActionType:
            return StepTypeName(static_cast<StepType>(value));
        case InspField::CondKind:
            return ConditionKindName(static_cast<ConditionKind>(value));
        case InspField::CondOp:
            return CompareOpName(static_cast<CompareOp>(value));
        case InspField::DetKind:
            return DetectKindName(static_cast<DetectKind>(value));
        case InspField::VarOp:
            return VarOpName(static_cast<VarOp>(value));
        default:
            return L"";
    }
}

void App::RebuildInspector() {
    inspectorFields_.clear();
    if (!IsBlueprintMode()) {
        LayoutInspectorFields();
        if (hwnd_ != nullptr) {
            RECT rc = Px(m_.inspectorCard);
            InvalidateRect(hwnd_, &rc, FALSE);
        }
        return;
    }
    const BlueprintNode* node = SelectedNode();
    if (node != nullptr) {
        int editCount = 0;
        int choiceCount = 0;
        auto addEdit = [&](InspField field, const std::wstring& label) {
            if (editCount >= 5) {
                return;
            }
            InspectorField f;
            f.field = field;
            f.kind = InspKind::Edit;
            f.label = label;
            f.control = inspEdits_[editCount++];
            inspectorFields_.push_back(f);
        };
        auto addChoice = [&](InspField field, const std::wstring& label) {
            if (choiceCount >= 2) {
                return;
            }
            InspectorField f;
            f.field = field;
            f.kind = InspKind::Choice;
            f.label = label;
            f.control = inspChoices_[choiceCount++];
            inspectorFields_.push_back(f);
        };
        auto addCheck = [&](InspField field, const std::wstring& label) {
            InspectorField f;
            f.field = field;
            f.kind = InspKind::Check;
            f.label = label;
            f.control = inspCheck_;
            inspectorFields_.push_back(f);
        };
        auto addPick = [&](const std::wstring& label) {
            InspectorField f;
            f.field = InspField::None;
            f.kind = InspKind::Pick;
            f.label = label;
            f.control = inspPick_;
            inspectorFields_.push_back(f);
        };

        switch (node->type) {
            case NodeType::Action: {
                addChoice(InspField::ActionType, Tr(L"动作类型"));
                const StepType type = node->action.type;
                if (StepUsesCoords(type)) {
                    addEdit(InspField::ActionX, Tr(L"X 坐标"));
                    addEdit(InspField::ActionY, Tr(L"Y 坐标"));
                    addPick(Tr(L"屏幕坐标"));
                }
                if (type == StepType::KeyPress) {
                    addEdit(InspField::ActionKey, Tr(L"按键 / 组合键（如 Enter、Ctrl+C）"));
                } else if (type == StepType::TextInput) {
                    addEdit(InspField::ActionText, Tr(L"文本内容"));
                } else if (type == StepType::Delay) {
                    addEdit(InspField::ActionDuration, Tr(L"等待时长（毫秒）"));
                }
                if (type != StepType::Delay) {
                    addEdit(InspField::ActionWait, Tr(L"完成后等待（毫秒）"));
                }
                break;
            }
            case NodeType::Condition: {
                addChoice(InspField::CondKind, Tr(L"条件类型"));
                switch (node->condKind) {
                    case ConditionKind::VariableCompare:
                        addEdit(InspField::CondVar, Tr(L"变量名"));
                        addChoice(InspField::CondOp, Tr(L"比较方式"));
                        addEdit(InspField::CondValue, Tr(L"比较值（整数）"));
                        break;
                    case ConditionKind::TimeBetween:
                        addEdit(InspField::CondTimeStart, Tr(L"开始时间（HH:MM 或 HH:MM:SS）"));
                        addEdit(InspField::CondTimeEnd, Tr(L"结束时间（支持跨午夜）"));
                        break;
                    case ConditionKind::SignalReceived:
                        addEdit(InspField::CondSignal, Tr(L"信号名称"));
                        break;
                    case ConditionKind::KeyDown:
                        addEdit(InspField::CondKey, Tr(L"按键（如 Shift、Ctrl+C、F9）"));
                        break;
                    case ConditionKind::MouseInRect:
                        addEdit(InspField::CondX1, Tr(L"矩形左上 X"));
                        addEdit(InspField::CondY1, Tr(L"矩形左上 Y"));
                        addEdit(InspField::CondX2, Tr(L"矩形右下 X"));
                        addEdit(InspField::CondY2, Tr(L"矩形右下 Y"));
                        break;
                    default:
                        break;
                }
                break;
            }
            case NodeType::StateDetect: {
                addChoice(InspField::DetKind, Tr(L"检测类型"));
                switch (node->detectKind) {
                    case DetectKind::PixelColor:
                        addEdit(InspField::DetX, Tr(L"像素 X 坐标"));
                        addEdit(InspField::DetY, Tr(L"像素 Y 坐标"));
                        addEdit(InspField::DetColor, Tr(L"目标颜色（#RRGGBB）"));
                        addEdit(InspField::DetTol, Tr(L"颜色容差（0–255）"));
                        break;
                    case DetectKind::ForegroundWindowTitle:
                        addEdit(InspField::DetText, Tr(L"前台窗口标题包含文本"));
                        break;
                    case DetectKind::WindowExists:
                        addEdit(InspField::DetText, Tr(L"窗口标题包含文本"));
                        break;
                    case DetectKind::ProcessRunning:
                        addEdit(InspField::DetText, Tr(L"进程名（可省略 .exe）"));
                        break;
                    default:
                        break;
                }
                break;
            }
            case NodeType::Broadcast:
                addEdit(InspField::SigName, Tr(L"信号名称"));
                addEdit(InspField::SigPayload, Tr(L"附带内容（可选）"));
                break;
            case NodeType::WaitBroadcast:
                addEdit(InspField::SigName, Tr(L"信号名称"));
                addEdit(InspField::SigTimeout, Tr(L"超时时间（毫秒，0 = 不超时）"));
                addCheck(InspField::SigLatch, Tr(L"之前已广播过则直接通过"));
                break;
            case NodeType::SetVariable:
                addEdit(InspField::VarName, Tr(L"变量名"));
                addChoice(InspField::VarOp, Tr(L"操作"));
                addEdit(InspField::VarValue, Tr(L"数值（整数）"));
                break;
            default:
                break;
        }

        suppressInspector_ = true;
        for (const InspectorField& f : inspectorFields_) {
            if (f.control == nullptr) {
                continue;
            }
            if (f.kind == InspKind::Edit) {
                SetWindowTextW(f.control, InspectorFieldText(*node, f.field).c_str());
            } else if (f.kind == InspKind::Choice) {
                SetWindowTextW(f.control, InspectorChoiceText(*node, f.field).c_str());
            } else if (f.kind == InspKind::Check) {
                ui::SetCheck(f.control, node->sigLatch);
            }
        }
        suppressInspector_ = false;
    }
    LayoutInspectorFields();
    if (hwnd_ != nullptr) {
        RECT rc = Px(m_.inspectorCard);
        InvalidateRect(hwnd_, &rc, FALSE);
    }
}

void App::ApplyInspectorField(InspField field, bool rebuildInspector) {
    if (suppressInspector_ || running_ || stopping_ || !IsBlueprintMode()) {
        return;
    }
    const InspectorField* fi = FindInspectorField(field);
    BlueprintNode* node = SelectedNode();
    if (fi == nullptr || node == nullptr || fi->control == nullptr) {
        return;
    }
    if (fi->kind == InspKind::Check) {
        node->sigLatch = ui::GetCheck(inspCheck_);
    } else if (fi->kind == InspKind::Edit) {
        const std::wstring raw = GetEditText(fi->control);
        switch (field) {
            case InspField::ActionX:
                node->action.x = ParseClampedInt(raw, -kMaxCoordAbs, kMaxCoordAbs, node->action.x);
                break;
            case InspField::ActionY:
                node->action.y = ParseClampedInt(raw, -kMaxCoordAbs, kMaxCoordAbs, node->action.y);
                break;
            case InspField::ActionKey:
                node->action.key = TruncateText(TrimWhitespace(raw), static_cast<size_t>(kMaxKeyLen));
                break;
            case InspField::ActionText:
                node->action.text = TruncateText(raw, static_cast<size_t>(kMaxTextLen));
                break;
            case InspField::ActionDuration:
                node->action.durationMs = ParseClampedInt(raw, 0, kMaxWaitMs, node->action.durationMs);
                break;
            case InspField::ActionWait:
                node->action.waitAfterMs = ParseClampedInt(raw, 0, kMaxWaitMs, node->action.waitAfterMs);
                break;
            case InspField::CondVar:
                node->condVar = TruncateText(TrimWhitespace(raw), static_cast<size_t>(kMaxVarNameLen));
                break;
            case InspField::CondValue:
                node->condValue = ParseClampedInt(raw, -kMaxVarValue, kMaxVarValue, node->condValue);
                break;
            case InspField::CondTimeStart:
                node->condTimeStart = TruncateText(TrimWhitespace(raw), 8);
                break;
            case InspField::CondTimeEnd:
                node->condTimeEnd = TruncateText(TrimWhitespace(raw), 8);
                break;
            case InspField::CondSignal:
                node->condSignal = TruncateText(TrimWhitespace(raw), static_cast<size_t>(kMaxSignalLen));
                break;
            case InspField::CondKey:
                node->condKey = TruncateText(TrimWhitespace(raw), static_cast<size_t>(kMaxKeyLen));
                break;
            case InspField::CondX1:
                node->condX1 = ParseClampedInt(raw, -kMaxCoordAbs, kMaxCoordAbs, node->condX1);
                break;
            case InspField::CondY1:
                node->condY1 = ParseClampedInt(raw, -kMaxCoordAbs, kMaxCoordAbs, node->condY1);
                break;
            case InspField::CondX2:
                node->condX2 = ParseClampedInt(raw, -kMaxCoordAbs, kMaxCoordAbs, node->condX2);
                break;
            case InspField::CondY2:
                node->condY2 = ParseClampedInt(raw, -kMaxCoordAbs, kMaxCoordAbs, node->condY2);
                break;
            case InspField::DetX:
                node->detX = ParseClampedInt(raw, -kMaxCoordAbs, kMaxCoordAbs, node->detX);
                break;
            case InspField::DetY:
                node->detY = ParseClampedInt(raw, -kMaxCoordAbs, kMaxCoordAbs, node->detY);
                break;
            case InspField::DetColor:
                node->detColor = TruncateText(TrimWhitespace(raw), static_cast<size_t>(kMaxColorTextLen));
                break;
            case InspField::DetTol:
                node->detTolerance = ParseClampedInt(raw, 0, 255, node->detTolerance);
                break;
            case InspField::DetText:
                node->detText = TruncateText(TrimWhitespace(raw), 128);
                break;
            case InspField::SigName:
                node->sigName = TruncateText(TrimWhitespace(raw), static_cast<size_t>(kMaxSignalLen));
                break;
            case InspField::SigPayload:
                node->sigPayload = TruncateText(raw, 128);
                break;
            case InspField::SigTimeout:
                node->sigTimeoutMs = ParseClampedInt(raw, 0, kMaxWaitMs, node->sigTimeoutMs);
                break;
            case InspField::VarName:
                node->varName = TruncateText(TrimWhitespace(raw), static_cast<size_t>(kMaxVarNameLen));
                break;
            case InspField::VarValue:
                node->varValue = ParseClampedInt(raw, -kMaxVarValue, kMaxVarValue, node->varValue);
                break;
            default:
                break;
        }
    } else {
        return;
    }
    if (rebuildInspector) {
        RebuildInspector();
    }
    OnBlueprintEdited(false);
}

void App::OnInspectorEditChanged(HWND edit) {
    if (suppressInspector_ || running_ || stopping_) {
        return;
    }
    const InspectorField* fi = FindInspectorFieldByControl(edit);
    if (fi == nullptr || fi->kind != InspKind::Edit) {
        return;
    }
    ApplyInspectorField(fi->field, false);
}

void App::OnInspectorChoiceClicked(HWND button) {
    if (suppressInspector_ || running_ || stopping_ || !IsBlueprintMode()) {
        return;
    }
    const InspectorField* fi = FindInspectorFieldByControl(button);
    BlueprintNode* node = SelectedNode();
    if (fi == nullptr || node == nullptr || fi->kind != InspKind::Choice) {
        return;
    }
    const InspField field = fi->field;
    const std::vector<int> options = InspectorChoiceOptions(field);
    if (options.empty()) {
        return;
    }
    int current = 0;
    switch (field) {
        case InspField::ActionType:
            current = static_cast<int>(node->action.type);
            break;
        case InspField::CondKind:
            current = static_cast<int>(node->condKind);
            break;
        case InspField::CondOp:
            current = static_cast<int>(node->condOp);
            break;
        case InspField::DetKind:
            current = static_cast<int>(node->detectKind);
            break;
        case InspField::VarOp:
            current = static_cast<int>(node->varOp);
            break;
        default:
            break;
    }
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        return;
    }
    for (size_t i = 0; i < options.size(); ++i) {
        const std::wstring label = InspectorChoiceOptionLabel(field, options[i]);
        AppendMenuW(menu, MF_STRING | (options[i] == current ? MF_CHECKED : 0), static_cast<UINT_PTR>(i + 1),
                    label.c_str());
    }
    RECT r = Px(fi->controlRect);
    MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&r), 2);
    SetForegroundWindow(hwnd_);
    const int cmd = static_cast<int>(TrackPopupMenuEx(
        menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, r.left, r.bottom + S(2),
        hwnd_, nullptr));
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (cmd < 1 || cmd > static_cast<int>(options.size())) {
        return;
    }
    const int value = options[static_cast<size_t>(cmd - 1)];
    if (value == current) {
        return;
    }
    switch (field) {
        case InspField::ActionType: {
            const StepType chosen = static_cast<StepType>(value);
            node->action.type = chosen;
            if (chosen == StepType::KeyPress && TrimWhitespace(node->action.key).empty()) {
                node->action.key = L"Enter";
            }
            if (chosen == StepType::Delay && node->action.durationMs <= 0) {
                node->action.durationMs = 500;
            }
            break;
        }
        case InspField::CondKind:
            node->condKind = static_cast<ConditionKind>(value);
            break;
        case InspField::CondOp:
            node->condOp = static_cast<CompareOp>(value);
            break;
        case InspField::DetKind:
            node->detectKind = static_cast<DetectKind>(value);
            break;
        case InspField::VarOp:
            node->varOp = static_cast<VarOp>(value);
            break;
        default:
            break;
    }
    OnBlueprintEdited(true);
}

void App::OnInspectorCheckToggled() {
    if (suppressInspector_ || running_ || stopping_) {
        return;
    }
    ApplyInspectorField(InspField::SigLatch, false);
}

void App::OnInspectorPickClicked() {
    PickCursorForSelectedNode();
}

void App::OnBlueprintEdited(bool rebuildInspector) {
    if (rebuildInspector) {
        RebuildInspector();
    }
    if (canvas_ != nullptr && IsWindow(canvas_)) {
        InvalidateRect(canvas_, nullptr, FALSE);
    }
    if (hwnd_ != nullptr) {
        RECT rc = Px(m_.inspectorCard);
        InvalidateRect(hwnd_, &rc, FALSE);
    }
    ScheduleSave();
    UpdateIdleStatus(false);
}

// ===========================================================================
// Blueprint painting (inspector card on the main window)
// ===========================================================================
void App::PaintBlueprintCards(Gdiplus::Graphics& g) {
    const RECT inspector = Px(m_.inspectorCard);
    const RECT bottom = Px(m_.bottomCard);
    DrawCard(g, inspector, Sf(10.0f), S(1));
    DrawCard(g, bottom, Sf(10.0f), S(1));

    const BlueprintNode* node = SelectedNode();
    DrawGpText(g, Tr(L"节点属性"), *fCardTitle_, Px(m_.inspectorTitle), kColorText);
    DrawGpText(g, node != nullptr ? Tr(L"修改会立即生效，并自动保存") : Tr(L"在画布中选择节点后编辑参数"), *fSmall_,
               Px(m_.inspectorHint), kColorMuted);
    if (node != nullptr) {
        DrawGpText(g, NodeDisplayTitle(*node), *fBold_, Px(m_.inspectorType), kColorText);
        DrawGpText(g, NodeTypeDescription(node->type), *fSmall_, Px(m_.inspectorDesc), kColorSecondary,
                   Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentNear, true, 2);
        DrawGpText(g, FormatTr(L"节点 #%d · %ls", node->id, FormatBlueprintStats(doc_.graph).c_str()), *fSmall_,
                   Px(m_.inspectorStats), kColorMuted);
    } else {
        DrawGpText(g, Tr(L"未选择节点"), *fBold_, Px(m_.inspectorEmpty1), kColorSecondary, Gdiplus::StringAlignmentCenter);
        DrawGpText(g, Tr(L"在画布中单击节点即可查看和编辑属性"), *fSmall_, Px(m_.inspectorEmpty2), kColorMuted,
                   Gdiplus::StringAlignmentCenter);
        DrawGpText(g, FormatBlueprintStats(doc_.graph), *fSmall_, Px(m_.inspectorStats), kColorMuted);
    }

    // Bottom card labels
    DrawGpText(g, Tr(L"循环次数"), *fSmall_, Px(m_.lblLoopCount), kColorSecondary);
    DrawGpText(g, Tr(L"0 = 无限"), *fSmall_, Px(m_.lblInfinite), kColorMuted);
    DrawGpText(g, Tr(L"循环间隔 (ms)"), *fSmall_, Px(m_.lblLoopInterval), kColorSecondary);
    DrawGpText(g, Tr(L"启动延时 (s)"), *fSmall_, Px(m_.lblStartDelay), kColorSecondary);
}

void App::PaintInspector(Gdiplus::Graphics& g) {
    for (const InspectorField& f : inspectorFields_) {
        if (!f.label.empty()) {
            DrawGpText(g, f.label, *fSmall_, Px(f.labelRect), kColorSecondary);
        }
        if (f.kind != InspKind::Edit || f.control == nullptr || IsWindowVisible(f.control) == FALSE) {
            continue;
        }
        const bool enabled = IsWindowEnabled(f.control) != FALSE;
        const bool focused = GetFocus() == f.control;
        const RECT frame = Px(f.controlRect);
        const float radius = Sf(6.0f);
        const Gdiplus::Color background = enabled ? kColorCard : kColorFieldBgDisabled;
        Gdiplus::Color border = enabled ? kColorFieldBorder : kColorFieldBorderDisabled;
        if (enabled && focused) {
            border = kColorAccent;
            RECT halo{frame.left - S(2), frame.top - S(2), frame.right + S(1), frame.bottom + S(1)};
            StrokeRoundRect(g, halo, Sf(8.0f), Gdiplus::Color(46, 37, 99, 235), Sf(1.5f));
        }
        FillRoundRect(g, frame, radius, background);
        RECT borderRect{frame.left, frame.top, frame.right - 1, frame.bottom - 1};
        StrokeRoundRect(g, borderRect, radius, border, focused && enabled ? Sf(1.6f) : 1.0f);
    }
}

// ===========================================================================
// Canvas transforms & hit testing
// ===========================================================================
void App::CanvasToLogical(POINT pt, float& lx, float& ly) const {
    const float scale = static_cast<float>(dpi_) / 96.0f;
    const float factor = canvasZoom_ * scale;
    lx = (static_cast<float>(pt.x) - canvasPanX_) / factor;
    ly = (static_cast<float>(pt.y) - canvasPanY_) / factor;
}

void App::LogicalToCanvas(float lx, float ly, float& px, float& py) const {
    const float scale = static_cast<float>(dpi_) / 96.0f;
    const float factor = canvasZoom_ * scale;
    px = lx * factor + canvasPanX_;
    py = ly * factor + canvasPanY_;
}

int App::HitTestNodeAt(float lx, float ly) const {
    const auto& nodes = doc_.graph.nodes;
    for (auto it = nodes.rbegin(); it != nodes.rend(); ++it) {
        const BlueprintNode& node = *it;
        if (lx >= static_cast<float>(node.x) && lx <= static_cast<float>(node.x) + kNodeWidth &&
            ly >= static_cast<float>(node.y) && ly <= static_cast<float>(node.y) + NodeHeight(node.type)) {
            return node.id;
        }
    }
    return -1;
}

bool App::HitTestPinAt(float lx, float ly, int& nodeId, bool& isOutput, int& port) const {
    const float tol = kNodePortRadius + 4.5f / std::max(0.2f, canvasZoom_);
    const auto& nodes = doc_.graph.nodes;
    for (auto it = nodes.rbegin(); it != nodes.rend(); ++it) {
        const BlueprintNode& node = *it;
        const int outputs = NodeOutputCount(node.type);
        for (int p = 0; p < outputs; ++p) {
            float px = 0.0f;
            float py = 0.0f;
            NodeOutputPin(node, p, px, py);
            if (std::fabs(lx - px) <= tol && std::fabs(ly - py) <= tol) {
                nodeId = node.id;
                isOutput = true;
                port = p;
                return true;
            }
        }
        if (node.type != NodeType::Start) {
            float px = 0.0f;
            float py = 0.0f;
            NodeInputPin(node, px, py);
            if (std::fabs(lx - px) <= tol && std::fabs(ly - py) <= tol) {
                nodeId = node.id;
                isOutput = false;
                port = 0;
                return true;
            }
        }
    }
    return false;
}

int App::HitTestLinkAt(float lx, float ly) const {
    const float tol = 7.0f + 4.0f / std::max(0.2f, canvasZoom_);
    int best = -1;
    float bestDist = tol;
    const auto& links = doc_.graph.links;
    for (size_t i = 0; i < links.size(); ++i) {
        const BlueprintNode* from = FindNode(doc_.graph, links[i].fromId);
        const BlueprintNode* to = FindNode(doc_.graph, links[i].toId);
        if (from == nullptr || to == nullptr) {
            continue;
        }
        float x1 = 0.0f;
        float y1 = 0.0f;
        float x2 = 0.0f;
        float y2 = 0.0f;
        NodeOutputPin(*from, links[i].port, x1, y1);
        NodeInputPin(*to, x2, y2);
        x2 -= 7.0f;
        const float dx = std::max(40.0f, std::min(180.0f, std::fabs(x2 - x1) * 0.5f));
        const float c1x = x1 + dx;
        const float c2x = x2 - dx;
        for (int s = 0; s <= 24; ++s) {
            const float t = static_cast<float>(s) / 24.0f;
            const float u = 1.0f - t;
            const float bx = u * u * u * x1 + 3 * u * u * t * c1x + 3 * u * t * t * c2x + t * t * t * x2;
            const float by = u * u * u * y1 + 3 * u * u * t * y1 + 3 * u * t * t * y2 + t * t * t * y2;
            const float dist = std::sqrt((lx - bx) * (lx - bx) + (ly - by) * (ly - by));
            if (dist < bestDist) {
                bestDist = dist;
                best = static_cast<int>(i);
            }
        }
    }
    return best;
}

RECT App::CanvasToolbarButtonRect(int index) const {
    const int x0 = S(12);
    const int y0 = S(12);
    const int h = S(30);
    const int w0 = S(112);
    const int w1 = S(96);
    const int gap = S(8);
    if (index == 0) {
        return RECT{x0, y0, x0 + w0, y0 + h};
    }
    return RECT{x0 + w0 + gap, y0, x0 + w0 + gap + w1, y0 + h};
}

int App::HitTestCanvasToolbar(POINT pt) const {
    for (int i = 0; i < 2; ++i) {
        RECT r = CanvasToolbarButtonRect(i);
        if (PtInRect(&r, pt) != FALSE) {
            return i;
        }
    }
    return -1;
}

// ===========================================================================
// Canvas painting
// ===========================================================================
void App::PaintCanvas(HWND hwnd, HDC hdc) {
    RECT cr{};
    GetClientRect(hwnd, &cr);
    const int cw = cr.right - cr.left;
    const int ch = cr.bottom - cr.top;
    if (cw <= 0 || ch <= 0) {
        return;
    }
    Gdiplus::Bitmap buffer(cw, ch, PixelFormat32bppPARGB);
    if (buffer.GetLastStatus() != Gdiplus::Ok) {
        FillRect(hdc, &cr, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        return;
    }
    const float scale = static_cast<float>(dpi_) / 96.0f;
    const float z = std::max(0.5f, std::min(canvasZoom_, 1.5f));

    {
        Gdiplus::Graphics g(&buffer);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
        Gdiplus::SolidBrush bg(Gdiplus::Color(0xFA, 0xFB, 0xFD));
        g.FillRectangle(&bg, 0, 0, cw, ch);

        // ---- Dot grid -----------------------------------------------------
        const float step = kGridSize * canvasZoom_ * scale;
        if (step >= 7.0f) {
            const float lx0 = (0.0f - canvasPanX_) / (canvasZoom_ * scale);
            const float ly0 = (0.0f - canvasPanY_) / (canvasZoom_ * scale);
            const float lx1 = (static_cast<float>(cw) - canvasPanX_) / (canvasZoom_ * scale);
            const float ly1 = (static_cast<float>(ch) - canvasPanY_) / (canvasZoom_ * scale);
            const float gx0 = std::floor(lx0 / kGridSize) * kGridSize;
            const float gy0 = std::floor(ly0 / kGridSize) * kGridSize;
            Gdiplus::SolidBrush dot(Gdiplus::Color(0xDD, 0xE3, 0xEC));
            const float dr = std::max(1.0f, Sf(1.4f));
            for (float gx = gx0; gx <= lx1 + kGridSize; gx += kGridSize) {
                for (float gy = gy0; gy <= ly1 + kGridSize; gy += kGridSize) {
                    float px = 0.0f;
                    float py = 0.0f;
                    LogicalToCanvas(gx, gy, px, py);
                    if (px < -2.0f || py < -2.0f || px > static_cast<float>(cw) + 2.0f ||
                        py > static_cast<float>(ch) + 2.0f) {
                        continue;
                    }
                    g.FillRectangle(&dot, px - dr * 0.5f, py - dr * 0.5f, dr, dr);
                }
            }
        }

        // ---- Wires --------------------------------------------------------
        auto drawCurve = [&](float x1, float y1, float x2, float y2, const Gdiplus::Color& color, float width,
                             bool arrow) {
            const float dx = std::max(40.0f, std::min(180.0f, std::fabs(x2 - x1) * 0.5f));
            float ax = 0.0f;
            float ay = 0.0f;
            float bx = 0.0f;
            float by = 0.0f;
            float cx = 0.0f;
            float cy = 0.0f;
            float ex = 0.0f;
            float ey = 0.0f;
            LogicalToCanvas(x1, y1, ax, ay);
            LogicalToCanvas(x1 + dx, y1, bx, by);
            LogicalToCanvas(x2 - dx, y2, cx, cy);
            LogicalToCanvas(x2, y2, ex, ey);
            Gdiplus::GraphicsPath path;
            path.AddBezier(ax, ay, bx, by, cx, cy, ex, ey);
            Gdiplus::Pen pen(color, width);
            g.DrawPath(&pen, &path);
            if (arrow) {
                const float a = std::max(5.0f, width * 2.8f);
                Gdiplus::PointF tri[3] = {
                    Gdiplus::PointF(ex - 1.0f, ey),
                    Gdiplus::PointF(ex - a - 1.0f, ey - a * 0.62f),
                    Gdiplus::PointF(ex - a - 1.0f, ey + a * 0.62f),
                };
                Gdiplus::SolidBrush brush(color);
                g.FillPolygon(&brush, tri, 3);
            }
        };

        const auto& links = doc_.graph.links;
        for (size_t i = 0; i < links.size(); ++i) {
            const BlueprintNode* from = FindNode(doc_.graph, links[i].fromId);
            const BlueprintNode* to = FindNode(doc_.graph, links[i].toId);
            if (from == nullptr || to == nullptr) {
                continue;
            }
            float x1 = 0.0f;
            float y1 = 0.0f;
            float x2 = 0.0f;
            float y2 = 0.0f;
            NodeOutputPin(*from, links[i].port, x1, y1);
            NodeInputPin(*to, x2, y2);
            const bool selected = static_cast<int>(i) == selectedLink_;
            const bool active = runningNodeId_ == links[i].fromId;
            Gdiplus::Color color = selected ? kColorAccent
                                            : (active ? Gdiplus::Color(0x25, 0x63, 0xEB)
                                                      : Gdiplus::Color(0x94, 0xA3, 0xB8));
            const float width = std::max(1.5f, (selected ? 2.6f : 2.0f) * canvasZoom_ * scale);
            drawCurve(x1, y1, x2 - 7.0f, y2, color, width, true);
        }

        // ---- Nodes --------------------------------------------------------
        Gdiplus::Font titleFont(fontFamily_.get(), 11.0f * z * scale, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font bodyFont(fontFamily_.get(), 11.0f * z * scale, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font smallFont(fontFamily_.get(), 10.0f * z * scale, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

        for (const BlueprintNode& node : doc_.graph.nodes) {
            const float nx = static_cast<float>(node.x);
            const float ny = static_cast<float>(node.y);
            float x0 = 0.0f;
            float y0 = 0.0f;
            float x1 = 0.0f;
            float y1 = 0.0f;
            LogicalToCanvas(nx, ny, x0, y0);
            LogicalToCanvas(nx + kNodeWidth, ny + NodeHeight(node.type), x1, y1);
            const float w = x1 - x0;
            const float h = y1 - y0;
            if (x1 < -4.0f || y1 < -4.0f || x0 > static_cast<float>(cw) + 4.0f || y0 > static_cast<float>(ch) + 4.0f) {
                continue;
            }
            const bool selected = node.id == selectedNodeId_;
            const bool runningNode = node.id == runningNodeId_;
            const Gdiplus::Color accent = NodeAccentColor(node.type);
            const float radius = std::max(4.0f, Sf(8.0f) * std::min(1.6f, z));
            const float headerH = std::max(Sf(20.0f), kNodeHeaderHeight * canvasZoom_ * scale);

            FillRoundRectF(g, x0, y0 + Sf(2.0f), w, h, radius, Gdiplus::Color(0xE4, 0xEA, 0xF2));
            FillRoundRectF(g, x0, y0, w, h, radius, kColorCard);
            {
                Gdiplus::GraphicsPath headerPath;
                AddTopRoundedPath(headerPath, x0, y0, w, headerH, radius);
                Gdiplus::SolidBrush headerBrush(accent);
                g.FillPath(&headerBrush, &headerPath);
            }

            const RECT titleRect{static_cast<int>(x0 + Sf(10.0f)), static_cast<int>(y0),
                                 static_cast<int>(x1 - Sf(34.0f)), static_cast<int>(y0 + headerH)};
            DrawGpText(g, NodeDisplayTitle(node), titleFont, titleRect, Gdiplus::Color(255, 255, 255, 255),
                       Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter);
            const RECT idRect{static_cast<int>(x1 - Sf(36.0f)), static_cast<int>(y0), static_cast<int>(x1 - Sf(8.0f)),
                              static_cast<int>(y0 + headerH)};
            DrawGpText(g, L"#" + std::to_wstring(node.id), smallFont, idRect,
                       Gdiplus::Color(220, 255, 255, 255), Gdiplus::StringAlignmentFar,
                       Gdiplus::StringAlignmentCenter);

            const float summaryTop = y0 + kNodeSummaryTop * canvasZoom_ * scale;
            const float summaryBottom = y0 + kNodePortsTop * canvasZoom_ * scale;
            const RECT summaryRect{static_cast<int>(x0 + Sf(10.0f)), static_cast<int>(summaryTop),
                                   static_cast<int>(x1 - Sf(10.0f)), static_cast<int>(summaryBottom)};
            DrawGpText(g, NodeSummary(node), bodyFont, summaryRect, Gdiplus::Color(0x33, 0x41, 0x55),
                       Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter);

            // Output ports
            const int outputs = NodeOutputCount(node.type);
            for (int p = 0; p < outputs; ++p) {
                float pinX = 0.0f;
                float pinY = 0.0f;
                NodeOutputPin(node, p, pinX, pinY);
                float cx = 0.0f;
                float cy = 0.0f;
                LogicalToCanvas(pinX, pinY, cx, cy);
                const float rowTop = y0 + (kNodePortsTop + p * kNodePortRowHeight) * canvasZoom_ * scale;
                const float rowBottom = y0 + (kNodePortsTop + (p + 1) * kNodePortRowHeight) * canvasZoom_ * scale;
                const bool branch = NodePortIsBranch(node.type, p);
                const RECT labelRect{static_cast<int>(x0 + Sf(8.0f)), static_cast<int>(rowTop),
                                     static_cast<int>(x1 - Sf(12.0f)), static_cast<int>(rowBottom)};
                DrawGpText(g, NodeOutputLabel(node.type, p), smallFont, labelRect,
                           branch ? Gdiplus::Color(0xB4, 0x53, 0x09) : Gdiplus::Color(0x64, 0x74, 0x8B),
                           Gdiplus::StringAlignmentFar, Gdiplus::StringAlignmentCenter);

                const bool hovered = canvasHoverPinNode_ == node.id && canvasHoverPinIsOutput_ && canvasHoverPinPort_ == p;
                const bool linkingFrom = canvasLinking_ && canvasLinkFromId_ == node.id && canvasLinkFromPort_ == p;
                const float pinR = std::max(3.2f, kNodePortRadius * canvasZoom_ * scale);
                Gdiplus::SolidBrush pinFill(linkingFrom || hovered ? accent : Gdiplus::Color(255, 255, 255, 255));
                Gdiplus::Pen pinPen(linkingFrom || hovered ? accent : Gdiplus::Color(0x94, 0xA3, 0xB8),
                                    std::max(1.2f, Sf(1.6f)));
                g.FillEllipse(&pinFill, cx - pinR, cy - pinR, pinR * 2.0f, pinR * 2.0f);
                g.DrawEllipse(&pinPen, cx - pinR, cy - pinR, pinR * 2.0f, pinR * 2.0f);
            }

            // Input port
            if (node.type != NodeType::Start) {
                float pinX = 0.0f;
                float pinY = 0.0f;
                NodeInputPin(node, pinX, pinY);
                float cx = 0.0f;
                float cy = 0.0f;
                LogicalToCanvas(pinX, pinY, cx, cy);
                const bool hovered = canvasHoverPinNode_ == node.id && !canvasHoverPinIsOutput_;
                const bool linkingTarget = canvasLinking_ && canvasLinkToId_ == node.id;
                const float pinR = std::max(3.2f, kNodePortRadius * canvasZoom_ * scale);
                Gdiplus::SolidBrush pinFill(linkingTarget || hovered ? accent : Gdiplus::Color(255, 255, 255, 255));
                Gdiplus::Pen pinPen(linkingTarget || hovered ? accent : Gdiplus::Color(0x94, 0xA3, 0xB8),
                                    std::max(1.2f, Sf(1.6f)));
                g.FillEllipse(&pinFill, cx - pinR, cy - pinR, pinR * 2.0f, pinR * 2.0f);
                g.DrawEllipse(&pinPen, cx - pinR, cy - pinR, pinR * 2.0f, pinR * 2.0f);
            }

            // Card border (drawn last so it sits above the header band edge)
            {
                Gdiplus::GraphicsPath cardPath;
                AddRoundPath(cardPath, x0, y0, w, h, radius);
                Gdiplus::Color borderColor = selected ? kColorAccent
                                                      : (runningNode ? Gdiplus::Color(0x10, 0xB9, 0x81)
                                                                     : Gdiplus::Color(0xDD, 0xE3, 0xEC));
                Gdiplus::Pen borderPen(borderColor, selected || runningNode ? Sf(2.2f) : 1.0f);
                g.DrawPath(&borderPen, &cardPath);
            }
        }

        // ---- Rubber band while linking --------------------------------------
        if (canvasLinking_) {
            const BlueprintNode* from = FindNode(doc_.graph, canvasLinkFromId_);
            if (from != nullptr) {
                float x1 = 0.0f;
                float y1 = 0.0f;
                NodeOutputPin(*from, canvasLinkFromPort_, x1, y1);
                float lx = 0.0f;
                float ly = 0.0f;
                CanvasToLogical(canvasMouse_, lx, ly);
                float x2 = lx;
                float y2 = ly;
                if (canvasLinkToId_ >= 0) {
                    const BlueprintNode* to = FindNode(doc_.graph, canvasLinkToId_);
                    if (to != nullptr) {
                        NodeInputPin(*to, x2, y2);
                        x2 -= 7.0f;
                    }
                }
                drawCurve(x1, y1, x2, y2, kColorAccent, std::max(1.8f, 2.2f * canvasZoom_ * scale),
                          canvasLinkToId_ >= 0);
            }
        }

        // ---- Toolbar --------------------------------------------------------
        const wchar_t* toolbarLabels[2] = {Tr(L"+ 添加节点"), Tr(L"适应视图")};
        for (int i = 0; i < 2; ++i) {
            const RECT r = CanvasToolbarButtonRect(i);
            const bool hovered = canvasHoverToolbar_ == i + 1;
            FillRoundRect(g, r, Sf(7.0f), hovered ? Gdiplus::Color(0xEF, 0xF6, 0xFF) : Gdiplus::Color(255, 255, 255, 255));
            RECT borderRect{r.left, r.top, r.right - 1, r.bottom - 1};
            StrokeRoundRect(g, borderRect, Sf(7.0f), hovered ? kColorAccent : Gdiplus::Color(0xDD, 0xE3, 0xEC), 1.0f);
            DrawGpText(g, toolbarLabels[i], *fSmallBold_, r, hovered ? kColorAccent : kColorTextSoft,
                       Gdiplus::StringAlignmentCenter, Gdiplus::StringAlignmentCenter);
        }

        // ---- Zoom badge -----------------------------------------------------
        {
            const std::wstring zoomText =
                FormatTr(L"缩放 %d%%", static_cast<int>(std::lround(canvasZoom_ * 100.0f)));
            const RECT zoomRect{cw - S(110), S(14), cw - S(14), S(34)};
            DrawGpText(g, zoomText, *fSmall_, zoomRect, kColorMuted, Gdiplus::StringAlignmentFar,
                       Gdiplus::StringAlignmentCenter);
        }

        // ---- Hint -----------------------------------------------------------
        {
            const RECT hintRect{S(14), ch - S(30), cw - S(14), ch - S(10)};
            DrawGpText(g, Tr(L"左键拖动节点 · 从右侧端口拖出连线 · 右键空白处添加节点 · 滚轮缩放"), *fSmall_, hintRect,
                       Gdiplus::Color(0x94, 0xA3, 0xB8), Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter);
        }
    }

    {
        Gdiplus::Graphics screen(hdc);
        screen.DrawImage(&buffer, 0, 0);
    }
}

// ===========================================================================
// Canvas messages & interaction
// ===========================================================================
LRESULT CALLBACK App::CanvasWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    App* self = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<App*>(create->lpCreateParams);
        if (self != nullptr) {
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (self == nullptr) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return self->OnCanvasMessage(hwnd, msg, wParam, lParam);
}

LRESULT App::OnCanvasMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            if (dc != nullptr) {
                PaintCanvas(hwnd, dc);
                EndPaint(hwnd, &ps);
            }
            return 0;
        }

        case WM_SIZE:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_LBUTTONDOWN: {
            const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            OnCanvasLButtonDown(pt);
            return 0;
        }

        case WM_LBUTTONUP: {
            const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            OnCanvasLButtonUp(pt);
            return 0;
        }

        case WM_LBUTTONDBLCLK: {
            const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            OnCanvasLButtonDblClk(pt);
            return 0;
        }

        case WM_RBUTTONUP: {
            const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            OnCanvasRButtonUp(pt);
            return 0;
        }

        case WM_MOUSEMOVE: {
            const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            OnCanvasMouseMove(pt, wParam);
            if (!canvasTrackMouse_) {
                TRACKMOUSEEVENT tme{};
                tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = hwnd;
                TrackMouseEvent(&tme);
                canvasTrackMouse_ = true;
            }
            return 0;
        }

        case WM_MOUSELEAVE:
            OnCanvasMouseLeave();
            return 0;

        case WM_MOUSEWHEEL: {
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(hwnd, &pt);
            OnCanvasMouseWheel(pt, GET_WHEEL_DELTA_WPARAM(wParam));
            return 0;
        }

        case WM_KEYDOWN:
            OnCanvasKeyDown(wParam);
            return 0;

        case WM_CHAR:
            return 0;

        case WM_GETDLGCODE:
            // Keep arrow keys / character keys for the canvas instead of the
            // dialog navigation performed by IsDialogMessageW on the main window.
            return DLGC_WANTARROWS | DLGC_WANTCHARS;

        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT) {
                POINT pt{};
                GetCursorPos(&pt);
                ScreenToClient(hwnd, &pt);
                OnCanvasSetCursor(pt);
                return TRUE;
            }
            break;

        case WM_CAPTURECHANGED:
            if (canvasPanning_ || canvasDraggingNode_ || canvasLinking_) {
                canvasPanning_ = false;
                canvasDraggingNode_ = false;
                canvasDragNodeId_ = -1;
                canvasNodeMoved_ = false;
                canvasLinking_ = false;
                canvasLinkFromId_ = -1;
                canvasLinkFromPort_ = 0;
                canvasLinkToId_ = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void App::OnCanvasLButtonDown(POINT pt) {
    if (running_ || stopping_ || !IsBlueprintMode()) {
        return;
    }
    SetFocus(canvas_);
    const int tb = HitTestCanvasToolbar(pt);
    if (tb >= 0) {
        canvasHoverToolbar_ = tb + 1;
        InvalidateRect(canvas_, nullptr, FALSE);
        if (tb == 0) {
            RECT br = CanvasToolbarButtonRect(0);
            POINT screenPt{br.left, br.bottom + S(4)};
            ClientToScreen(canvas_, &screenPt);
            RECT cr{};
            GetClientRect(canvas_, &cr);
            const POINT center{(cr.left + cr.right) / 2, (cr.top + cr.bottom) / 2 + S(30)};
            float lx = 0.0f;
            float ly = 0.0f;
            CanvasToLogical(center, lx, ly);
            ShowCanvasAddMenu(screenPt, lx, ly);
        } else {
            FitCanvasView();
        }
        return;
    }

    float lx = 0.0f;
    float ly = 0.0f;
    CanvasToLogical(pt, lx, ly);

    int pinNode = -1;
    bool pinOutput = false;
    int pinPort = 0;
    if (HitTestPinAt(lx, ly, pinNode, pinOutput, pinPort) && pinOutput) {
        canvasLinking_ = true;
        canvasLinkFromId_ = pinNode;
        canvasLinkFromPort_ = pinPort;
        canvasLinkToId_ = -1;
        canvasMouse_ = pt;
        if (selectedNodeId_ != pinNode || selectedLink_ != -1) {
            selectedNodeId_ = pinNode;
            selectedLink_ = -1;
            RebuildInspector();
        }
        SetCapture(canvas_);
        InvalidateRect(canvas_, nullptr, FALSE);
        return;
    }

    const int nodeId = HitTestNodeAt(lx, ly);
    if (nodeId >= 0) {
        const BlueprintNode* node = FindNode(doc_.graph, nodeId);
        if (selectedNodeId_ != nodeId || selectedLink_ != -1) {
            selectedNodeId_ = nodeId;
            selectedLink_ = -1;
            RebuildInspector();
        }
        if (node != nullptr) {
            canvasDraggingNode_ = true;
            canvasDragNodeId_ = nodeId;
            canvasDragOffsetX_ = lx - static_cast<float>(node->x);
            canvasDragOffsetY_ = ly - static_cast<float>(node->y);
            canvasNodeMoved_ = false;
            SetCapture(canvas_);
        }
        InvalidateRect(canvas_, nullptr, FALSE);
        return;
    }

    const int link = HitTestLinkAt(lx, ly);
    if (link >= 0) {
        selectedLink_ = link;
        selectedNodeId_ = -1;
        RebuildInspector();
        InvalidateRect(canvas_, nullptr, FALSE);
        return;
    }

    if (selectedNodeId_ != -1 || selectedLink_ != -1) {
        selectedNodeId_ = -1;
        selectedLink_ = -1;
        RebuildInspector();
    }
    canvasPanning_ = true;
    canvasPanStart_ = pt;
    canvasPanStartX_ = canvasPanX_;
    canvasPanStartY_ = canvasPanY_;
    SetCapture(canvas_);
    InvalidateRect(canvas_, nullptr, FALSE);
}

void App::OnCanvasLButtonUp(POINT pt) {
    if (running_ || stopping_) {
        if (GetCapture() == canvas_) {
            ReleaseCapture();
        }
        return;
    }
    if (canvasLinking_) {
        float lx = 0.0f;
        float ly = 0.0f;
        CanvasToLogical(pt, lx, ly);
        int target = -1;
        int pinNode = -1;
        bool pinOutput = false;
        int pinPort = 0;
        if (HitTestPinAt(lx, ly, pinNode, pinOutput, pinPort)) {
            if (!pinOutput) {
                target = pinNode;
            }
        } else {
            const int hitNode = HitTestNodeAt(lx, ly);
            if (hitNode >= 0) {
                target = hitNode;
            }
        }
        const int fromId = canvasLinkFromId_;
        const int fromPort = canvasLinkFromPort_;
        canvasLinking_ = false;
        canvasLinkFromId_ = -1;
        canvasLinkFromPort_ = 0;
        canvasLinkToId_ = -1;
        if (GetCapture() == canvas_) {
            ReleaseCapture();
        }
        if (target >= 0 && target != fromId) {
            if (AddOrReplaceLink(doc_.graph, fromId, fromPort, target)) {
                OnBlueprintEdited(false);
            } else {
                SetTransientStatus(Tr(L"无法连接：开始节点不能作为目标，或连线数量已达上限"), StatusKind::Warning, 2200);
            }
        }
        InvalidateRect(canvas_, nullptr, FALSE);
        return;
    }
    if (canvasDraggingNode_) {
        const bool moved = canvasNodeMoved_;
        canvasDraggingNode_ = false;
        canvasDragNodeId_ = -1;
        canvasNodeMoved_ = false;
        if (GetCapture() == canvas_) {
            ReleaseCapture();
        }
        if (moved) {
            OnBlueprintEdited(false);
        }
        InvalidateRect(canvas_, nullptr, FALSE);
        return;
    }
    if (canvasPanning_) {
        canvasPanning_ = false;
        if (GetCapture() == canvas_) {
            ReleaseCapture();
        }
    }
}

void App::OnCanvasLButtonDblClk(POINT pt) {
    if (running_ || stopping_ || !IsBlueprintMode()) {
        return;
    }
    float lx = 0.0f;
    float ly = 0.0f;
    CanvasToLogical(pt, lx, ly);
    const int nodeId = HitTestNodeAt(lx, ly);
    if (nodeId < 0) {
        return;
    }
    if (selectedNodeId_ != nodeId || selectedLink_ != -1) {
        selectedNodeId_ = nodeId;
        selectedLink_ = -1;
        RebuildInspector();
        InvalidateRect(canvas_, nullptr, FALSE);
    }
    for (const InspectorField& f : inspectorFields_) {
        if (f.kind == InspKind::Edit && f.control != nullptr) {
            SetFocus(f.control);
            SendMessageW(f.control, EM_SETSEL, 0, -1);
            break;
        }
    }
}

void App::OnCanvasRButtonUp(POINT pt) {
    if (running_ || stopping_ || !IsBlueprintMode()) {
        return;
    }
    float lx = 0.0f;
    float ly = 0.0f;
    CanvasToLogical(pt, lx, ly);
    POINT screen = pt;
    ClientToScreen(canvas_, &screen);
    const int nodeId = HitTestNodeAt(lx, ly);
    if (nodeId >= 0) {
        const BlueprintNode* node = FindNode(doc_.graph, nodeId);
        const bool isStart = node != nullptr && node->type == NodeType::Start;
        HMENU menu = CreatePopupMenu();
        if (menu == nullptr) {
            return;
        }
        AppendMenuW(menu, MF_STRING | (isStart ? MF_GRAYED : 0), 1, Tr(L"删除节点"));
        AppendMenuW(menu, MF_STRING | (isStart ? MF_GRAYED : 0), 2, Tr(L"断开此节点的全部连线"));
        SetForegroundWindow(hwnd_);
        const int cmd = static_cast<int>(TrackPopupMenuEx(
            menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, screen.x, screen.y,
            hwnd_, nullptr));
        PostMessageW(hwnd_, WM_NULL, 0, 0);
        DestroyMenu(menu);
        if (cmd == 1) {
            selectedNodeId_ = nodeId;
            selectedLink_ = -1;
            RebuildInspector();
            DeleteSelectedBlueprintItem();
        } else if (cmd == 2 && !isStart) {
            RemoveLinksForNode(doc_.graph, nodeId);
            OnBlueprintEdited(false);
            SetTransientStatus(Tr(L"已断开该节点的全部连线"), StatusKind::Neutral, 1400);
        }
        return;
    }
    const int link = HitTestLinkAt(lx, ly);
    if (link >= 0) {
        HMENU menu = CreatePopupMenu();
        if (menu == nullptr) {
            return;
        }
        AppendMenuW(menu, MF_STRING, 1, Tr(L"删除连线"));
        SetForegroundWindow(hwnd_);
        const int cmd = static_cast<int>(TrackPopupMenuEx(
            menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, screen.x, screen.y,
            hwnd_, nullptr));
        PostMessageW(hwnd_, WM_NULL, 0, 0);
        DestroyMenu(menu);
        if (cmd == 1) {
            selectedLink_ = link;
            selectedNodeId_ = -1;
            RebuildInspector();
            DeleteSelectedBlueprintItem();
        }
        return;
    }
    ShowCanvasAddMenu(screen, lx, ly);
}

void App::OnCanvasMouseMove(POINT pt, WPARAM keys) {
    (void)keys;
    if (running_ || stopping_) {
        return;
    }
    canvasMouse_ = pt;
    float lx = 0.0f;
    float ly = 0.0f;
    CanvasToLogical(pt, lx, ly);

    if (canvasPanning_) {
        canvasPanX_ = canvasPanStartX_ + static_cast<float>(pt.x - canvasPanStart_.x);
        canvasPanY_ = canvasPanStartY_ + static_cast<float>(pt.y - canvasPanStart_.y);
        InvalidateRect(canvas_, nullptr, FALSE);
        return;
    }
    if (canvasDraggingNode_) {
        BlueprintNode* node = FindNode(doc_.graph, canvasDragNodeId_);
        if (node != nullptr) {
            float nx = lx - canvasDragOffsetX_;
            float ny = ly - canvasDragOffsetY_;
            if (prefs_.blueprintGridSnap) {
                nx = std::round(nx / kGridSize) * kGridSize;
                ny = std::round(ny / kGridSize) * kGridSize;
            }
            const int ix = ClampInt(static_cast<int>(std::lround(nx)), -kMaxNodeCoord, kMaxNodeCoord);
            const int iy = ClampInt(static_cast<int>(std::lround(ny)), -kMaxNodeCoord, kMaxNodeCoord);
            if (ix != node->x || iy != node->y) {
                node->x = ix;
                node->y = iy;
                canvasNodeMoved_ = true;
            }
        }
        InvalidateRect(canvas_, nullptr, FALSE);
        return;
    }

    const int hoverToolbar = HitTestCanvasToolbar(pt) + 1;
    int pinNode = -1;
    bool pinOutput = false;
    int pinPort = 0;
    HitTestPinAt(lx, ly, pinNode, pinOutput, pinPort);
    int linkTo = -1;
    if (canvasLinking_) {
        if (pinNode >= 0 && !pinOutput && pinNode != canvasLinkFromId_) {
            linkTo = pinNode;
        } else {
            const int hitNode = HitTestNodeAt(lx, ly);
            if (hitNode >= 0 && hitNode != canvasLinkFromId_) {
                linkTo = hitNode;
            }
        }
    }
    const bool changed = hoverToolbar != canvasHoverToolbar_ || pinNode != canvasHoverPinNode_ ||
                         pinOutput != canvasHoverPinIsOutput_ || pinPort != canvasHoverPinPort_ ||
                         linkTo != canvasLinkToId_;
    canvasHoverToolbar_ = hoverToolbar;
    canvasHoverPinNode_ = pinNode;
    canvasHoverPinIsOutput_ = pinOutput;
    canvasHoverPinPort_ = pinPort;
    canvasLinkToId_ = linkTo;
    if (changed || canvasLinking_) {
        InvalidateRect(canvas_, nullptr, FALSE);
    }
}

void App::OnCanvasMouseLeave() {
    canvasTrackMouse_ = false;
    const bool changed = canvasHoverToolbar_ != 0 || canvasHoverPinNode_ != -1 || canvasLinkToId_ != -1;
    canvasHoverToolbar_ = 0;
    canvasHoverPinNode_ = -1;
    canvasHoverPinIsOutput_ = false;
    canvasHoverPinPort_ = 0;
    if (!canvasLinking_) {
        canvasLinkToId_ = -1;
    }
    if (changed && canvas_ != nullptr) {
        InvalidateRect(canvas_, nullptr, FALSE);
    }
}

void App::OnCanvasMouseWheel(POINT pt, int delta) {
    if (running_ || stopping_ || delta == 0) {
        return;
    }
    float lx = 0.0f;
    float ly = 0.0f;
    CanvasToLogical(pt, lx, ly);
    const float factor = delta > 0 ? 1.1f : 1.0f / 1.1f;
    float next = canvasZoom_ * factor;
    next = std::max(kMinZoom, std::min(kMaxZoom, next));
    if (std::fabs(next - canvasZoom_) < 0.0001f) {
        return;
    }
    canvasZoom_ = next;
    const float scale = static_cast<float>(dpi_) / 96.0f;
    canvasPanX_ = static_cast<float>(pt.x) - lx * next * scale;
    canvasPanY_ = static_cast<float>(pt.y) - ly * next * scale;
    InvalidateRect(canvas_, nullptr, FALSE);
}

void App::OnCanvasKeyDown(WPARAM vk) {
    if (running_ || stopping_ || !IsBlueprintMode()) {
        return;
    }
    switch (vk) {
        case VK_DELETE:
        case VK_BACK:
            DeleteSelectedBlueprintItem();
            break;
        case VK_ESCAPE:
            if (canvasLinking_) {
                canvasLinking_ = false;
                canvasLinkFromId_ = -1;
                canvasLinkFromPort_ = 0;
                canvasLinkToId_ = -1;
                if (GetCapture() == canvas_) {
                    ReleaseCapture();
                }
                InvalidateRect(canvas_, nullptr, FALSE);
            } else if (selectedNodeId_ != -1 || selectedLink_ != -1) {
                selectedNodeId_ = -1;
                selectedLink_ = -1;
                RebuildInspector();
                InvalidateRect(canvas_, nullptr, FALSE);
            }
            break;
        case 'F':
            FitCanvasView();
            break;
        case VK_LEFT:
        case VK_RIGHT:
        case VK_UP:
        case VK_DOWN: {
            BlueprintNode* node = SelectedNode();
            if (node == nullptr) {
                break;
            }
            const int step = (GetKeyState(VK_SHIFT) & 0x8000) != 0 ? 10 : 2;
            int dx = 0;
            int dy = 0;
            if (vk == VK_LEFT) {
                dx = -step;
            } else if (vk == VK_RIGHT) {
                dx = step;
            } else if (vk == VK_UP) {
                dy = -step;
            } else {
                dy = step;
            }
            node->x = ClampInt(node->x + dx, -kMaxNodeCoord, kMaxNodeCoord);
            node->y = ClampInt(node->y + dy, -kMaxNodeCoord, kMaxNodeCoord);
            OnBlueprintEdited(false);
            break;
        }
        default:
            break;
    }
}

void App::OnCanvasSetCursor(POINT pt) {
    if (running_ || stopping_) {
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        return;
    }
    if (HitTestCanvasToolbar(pt) >= 0) {
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return;
    }
    float lx = 0.0f;
    float ly = 0.0f;
    CanvasToLogical(pt, lx, ly);
    int pinNode = -1;
    bool pinOutput = false;
    int pinPort = 0;
    if (canvasLinking_) {
        SetCursor(LoadCursorW(nullptr, IDC_CROSS));
        return;
    }
    if (HitTestPinAt(lx, ly, pinNode, pinOutput, pinPort)) {
        SetCursor(LoadCursorW(nullptr, IDC_CROSS));
        return;
    }
    if (HitTestNodeAt(lx, ly) >= 0) {
        SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
        return;
    }
    if (HitTestLinkAt(lx, ly) >= 0) {
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return;
    }
    if (canvasPanning_) {
        SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
        return;
    }
    SetCursor(LoadCursorW(nullptr, IDC_ARROW));
}

void App::ShowCanvasAddMenu(POINT screenPt, float logicalX, float logicalY) {
    if (running_ || stopping_ || !IsBlueprintMode()) {
        return;
    }
    if (static_cast<int>(doc_.graph.nodes.size()) >= kMaxNodes) {
        SetTransientStatus(FormatTr(L"最多支持 %d 个节点", kMaxNodes), StatusKind::Warning, 2200);
        return;
    }
    struct Entry {
        NodeType type;
        const wchar_t* desc;
    };
    const Entry entries[] = {
        {NodeType::Action, Tr(L"点击 / 移动 / 按键 / 文本 / 延时")},
        {NodeType::Condition, Tr(L"按预设条件分支：成立 / 不成立")},
        {NodeType::StateDetect, Tr(L"像素 / 窗口 / 进程状态分支")},
        {NodeType::Broadcast, Tr(L"发布命名信号")},
        {NodeType::WaitBroadcast, Tr(L"等待信号，支持超时")},
        {NodeType::SetVariable, Tr(L"赋值 / 加 / 减")},
        {NodeType::End, Tr(L"结束本轮执行")},
    };
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        return;
    }
    for (int i = 0; i < 7; ++i) {
        const std::wstring label = std::wstring(NodeTypeName(entries[i].type)) + L"\t" + entries[i].desc;
        AppendMenuW(menu, MF_STRING, static_cast<UINT_PTR>(i + 1), label.c_str());
    }
    SetForegroundWindow(hwnd_);
    const int cmd = static_cast<int>(TrackPopupMenuEx(
        menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, screenPt.x, screenPt.y,
        hwnd_, nullptr));
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (cmd >= 1 && cmd <= 7) {
        AddNodeAt(entries[cmd - 1].type, logicalX, logicalY);
    }
}

void App::AddNodeAt(NodeType type, float logicalX, float logicalY) {
    if (running_ || stopping_ || !IsBlueprintMode()) {
        return;
    }
    if (static_cast<int>(doc_.graph.nodes.size()) >= kMaxNodes) {
        SetTransientStatus(FormatTr(L"最多支持 %d 个节点", kMaxNodes), StatusKind::Warning, 2200);
        return;
    }
    if (type == NodeType::Start) {
        SetTransientStatus(Tr(L"开始节点只能有一个，新建蓝图时已自动创建"), StatusKind::Warning, 2200);
        return;
    }
    float x = logicalX;
    float y = logicalY;
    if (prefs_.blueprintGridSnap) {
        x = std::round(x / kGridSize) * kGridSize;
        y = std::round(y / kGridSize) * kGridSize;
    }
    const int id = NextNodeId(doc_.graph);
    BlueprintNode node = MakeNode(type, id, ClampInt(static_cast<int>(std::lround(x)), -kMaxNodeCoord, kMaxNodeCoord),
                                  ClampInt(static_cast<int>(std::lround(y)), -kMaxNodeCoord, kMaxNodeCoord));
    doc_.graph.nodes.push_back(node);
    selectedNodeId_ = id;
    selectedLink_ = -1;
    OnBlueprintEdited(true);
    SetTransientStatus(FormatTr(L"已添加节点：%ls", NodeTypeName(type)), StatusKind::Neutral, 1400);
}

void App::DeleteSelectedBlueprintItem() {
    if (running_ || stopping_ || !IsBlueprintMode()) {
        return;
    }
    if (selectedNodeId_ >= 0) {
        const BlueprintNode* node = FindNode(doc_.graph, selectedNodeId_);
        if (node != nullptr && node->type == NodeType::Start) {
            SetTransientStatus(Tr(L"开始节点不能删除"), StatusKind::Warning, 1800);
            return;
        }
        const int removedId = selectedNodeId_;
        RemoveNode(doc_.graph, removedId);
        selectedNodeId_ = -1;
        selectedLink_ = -1;
        OnBlueprintEdited(true);
        SetTransientStatus(FormatTr(L"已删除节点 #%d", removedId), StatusKind::Neutral, 1400);
    } else if (selectedLink_ >= 0 && selectedLink_ < static_cast<int>(doc_.graph.links.size())) {
        doc_.graph.links.erase(doc_.graph.links.begin() + selectedLink_);
        selectedLink_ = -1;
        OnBlueprintEdited(false);
        SetTransientStatus(Tr(L"已删除连线"), StatusKind::Neutral, 1400);
    }
}

void App::FitCanvasView() {
    if (canvas_ == nullptr || !IsBlueprintMode()) {
        return;
    }
    RECT cr{};
    GetClientRect(canvas_, &cr);
    const int cw = cr.right - cr.left;
    const int ch = cr.bottom - cr.top;
    if (cw <= 0 || ch <= 0) {
        return;
    }
    const auto& nodes = doc_.graph.nodes;
    if (nodes.empty()) {
        canvasZoom_ = 1.0f;
        canvasPanX_ = 0.0f;
        canvasPanY_ = 0.0f;
        InvalidateRect(canvas_, nullptr, FALSE);
        return;
    }
    float minX = static_cast<float>(nodes[0].x);
    float minY = static_cast<float>(nodes[0].y);
    float maxX = static_cast<float>(nodes[0].x) + kNodeWidth;
    float maxY = static_cast<float>(nodes[0].y) + NodeHeight(nodes[0].type);
    for (const BlueprintNode& node : nodes) {
        minX = std::min(minX, static_cast<float>(node.x));
        minY = std::min(minY, static_cast<float>(node.y));
        maxX = std::max(maxX, static_cast<float>(node.x) + kNodeWidth);
        maxY = std::max(maxY, static_cast<float>(node.y) + NodeHeight(node.type));
    }
    const float scale = static_cast<float>(dpi_) / 96.0f;
    const float padX = static_cast<float>(S(28));
    const float topPad = static_cast<float>(S(52));
    const float bottomPad = static_cast<float>(S(34));
    const float availW = std::max(60.0f, static_cast<float>(cw) - 2.0f * padX);
    const float availH = std::max(60.0f, static_cast<float>(ch) - topPad - bottomPad);
    const float bw = std::max(1.0f, maxX - minX);
    const float bh = std::max(1.0f, maxY - minY);
    float zoom = std::min(availW / (bw * scale), availH / (bh * scale));
    zoom = std::max(kMinZoom, std::min(1.4f, zoom));
    canvasZoom_ = zoom;
    const float centerX = (minX + maxX) * 0.5f;
    const float centerY = (minY + maxY) * 0.5f;
    canvasPanX_ = static_cast<float>(cw) * 0.5f - centerX * zoom * scale;
    canvasPanY_ = (topPad + (static_cast<float>(ch) - bottomPad)) * 0.5f - centerY * zoom * scale;
    InvalidateRect(canvas_, nullptr, FALSE);
}

void App::ResetCanvasZoom() {
    canvasZoom_ = 1.0f;
    if (canvas_ != nullptr) {
        InvalidateRect(canvas_, nullptr, FALSE);
    }
}

void App::PickCursorForSelectedNode() {
    if (running_ || stopping_ || !IsBlueprintMode()) {
        return;
    }
    BlueprintNode* node = SelectedNode();
    if (node == nullptr) {
        SetTransientStatus(Tr(L"请先在画布中选择一个节点，再按 F7 拾取坐标"), StatusKind::Warning, 2200);
        return;
    }
    POINT cursor{};
    GetCursorPos(&cursor);
    const int cx = ClampInt(cursor.x, -kMaxCoordAbs, kMaxCoordAbs);
    const int cy = ClampInt(cursor.y, -kMaxCoordAbs, kMaxCoordAbs);
    bool changed = false;
    if (node->type == NodeType::Action && StepUsesCoords(node->action.type)) {
        node->action.x = cx;
        node->action.y = cy;
        changed = true;
    } else if (node->type == NodeType::StateDetect && node->detectKind == DetectKind::PixelColor) {
        node->detX = cx;
        node->detY = cy;
        changed = true;
    }
    if (!changed) {
        SetTransientStatus(Tr(L"当前节点没有可拾取的坐标（仅动作点击 / 移动与像素颜色检测）"), StatusKind::Warning, 2600);
        return;
    }
    OnBlueprintEdited(true);
    SetTransientStatus(FormatTr(L"已拾取坐标 (%d, %d)", cx, cy), StatusKind::Success, 1800);
}

}  // namespace clickflow
