#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <UIAutomation.h>
#include <psapi.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cctype>
#include <cwctype>
#include <cmath>
#include <functional>
#include <iostream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#ifdef _MSC_VER
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "uiautomationcore.lib")
#endif

using namespace Gdiplus;

namespace {

std::string Utf8(const std::wstring& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string out(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), n, nullptr, nullptr);
    return out;
}

std::string J(const std::string& s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[7]; snprintf(buf, sizeof(buf), "\\u%04x", c); out += buf;
            } else out += (char)c;
        }
    }
    return out + "\"";
}

std::wstring WindowText(HWND hwnd) {
    int n = GetWindowTextLengthW(hwnd);
    if (n <= 0) return {};
    std::wstring s(n + 1, L'\0');
    GetWindowTextW(hwnd, s.data(), n + 1);
    s.resize(wcslen(s.c_str()));
    return s;
}

std::wstring ClassName(HWND hwnd) {
    wchar_t buf[256]{};
    GetClassNameW(hwnd, buf, 256);
    return buf;
}

std::wstring ProcessName(DWORD pid) {
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return {};
    wchar_t path[MAX_PATH]{};
    DWORD size = MAX_PATH;
    QueryFullProcessImageNameW(p, 0, path, &size);
    CloseHandle(p);
    std::wstring s(path);
    auto pos = s.find_last_of(L"\\/");
    return pos == std::wstring::npos ? s : s.substr(pos + 1);
}

RECT WindowRect(HWND hwnd) {
    RECT r{};
    GetWindowRect(hwnd, &r);
    return r;
}

std::wstring ArgValue(const std::vector<std::wstring>& args, const std::wstring& name, const std::wstring& fallback = L"") {
    for (size_t i = 0; i + 1 < args.size(); ++i)
        if (_wcsicmp(args[i].c_str(), name.c_str()) == 0) return args[i + 1];
    return fallback;
}

long long ArgLong(const std::vector<std::wstring>& args, const std::wstring& name, long long fallback = 0) {
    auto v = ArgValue(args, name);
    return v.empty() ? fallback : _wtoi64(v.c_str());
}

struct WindowRow {
    HWND hwnd{};
    DWORD pid{};
    std::wstring process;
    std::wstring title;
    std::wstring cls;
    RECT rect{};
    bool visible{};
};

bool ProcessInJob(DWORD pid, HANDLE job) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return false;
    BOOL member = FALSE;
    const BOOL checked = IsProcessInJob(process, job, &member);
    CloseHandle(process);
    return checked && member;
}

struct JobHandle {
    HANDLE handle = nullptr;
    ~JobHandle() { if (handle) CloseHandle(handle); }
};

unsigned long long FileTimeNumber(const FILETIME& time) {
    return (static_cast<unsigned long long>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

bool SameProcessImage(HANDLE process, std::wstring expected) {
    std::replace(expected.begin(), expected.end(), L'/', L'\\');
    std::wstring actual(32768, L'\0');
    auto length = static_cast<DWORD>(actual.size());
    if (!QueryFullProcessImageNameW(process, 0, actual.data(), &length)) return false;
    actual.resize(length);
    return _wcsicmp(actual.c_str(), expected.c_str()) == 0;
}

bool SameDesktopSession(DWORD process) {
    DWORD caller = 0;
    DWORD target = 0;
    return ProcessIdToSessionId(GetCurrentProcessId(), &caller) &&
           ProcessIdToSessionId(process, &target) && caller == target;
}

bool CompanionAlreadyRunning(const std::wstring& exe) {
    const auto separator = exe.find_last_of(L"\\/");
    const auto image = exe.substr(separator == std::wstring::npos ? 0 : separator + 1);
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) throw std::runtime_error("cannot enumerate desktop processes");
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool existing = false;
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
        if (_wcsicmp(entry.szExeFile, image.c_str()) != 0 || !SameDesktopSession(entry.th32ProcessID))
            continue;
        const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
        existing = !process || SameProcessImage(process, exe);
        if (process) CloseHandle(process);
        if (existing) break;
    }
    CloseHandle(snapshot);
    return existing;
}

std::vector<WindowRow> EnumTopWindows() {
    std::vector<WindowRow> rows;
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        auto* out = reinterpret_cast<std::vector<WindowRow>*>(lp);
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        WindowRow row;
        row.hwnd = h;
        row.pid = pid;
        row.process = ProcessName(pid);
        row.title = WindowText(h);
        row.cls = ClassName(h);
        row.rect = WindowRect(h);
        row.visible = IsWindowVisible(h) != FALSE;
        if (!row.title.empty()) out->push_back(row);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&rows));
    return rows;
}

void PrintWindowJson(const WindowRow& r) {
    RECT client{};
    GetClientRect(r.hwnd, &client);
    POINT clientOrigin{};
    ClientToScreen(r.hwnd, &clientOrigin);
    std::cout << "{"
              << "\"handle\":" << (long long)reinterpret_cast<intptr_t>(r.hwnd) << ","
              << "\"processId\":" << r.pid << ","
              << "\"processName\":" << J(Utf8(r.process)) << ","
              << "\"title\":" << J(Utf8(r.title)) << ","
              << "\"className\":" << J(Utf8(r.cls)) << ","
              << "\"x\":" << r.rect.left << ",\"y\":" << r.rect.top << ","
              << "\"width\":" << (r.rect.right - r.rect.left) << ",\"height\":" << (r.rect.bottom - r.rect.top) << ","
              << "\"clientX\":" << clientOrigin.x << ",\"clientY\":" << clientOrigin.y << ","
              << "\"clientWidth\":" << (client.right - client.left)
              << ",\"clientHeight\":" << (client.bottom - client.top) << ","
              << "\"dpi\":" << GetDpiForWindow(r.hwnd) << ","
              << "\"foreground\":" << (GetForegroundWindow() == r.hwnd ? "true" : "false") << ","
              << "\"visible\":" << (r.visible ? "true" : "false") << "}";
}

bool RegexMatch(const std::wstring& value, const std::wstring& pattern) {
    if (pattern.empty()) return true;
    try { return std::regex_search(value, std::wregex(pattern, std::regex::icase)); }
    catch (...) { return value.find(pattern) != std::wstring::npos; }
}

std::wstring ControlTypeName(CONTROLTYPEID id) {
    switch (id) {
    case UIA_ButtonControlTypeId: return L"Button";
    case UIA_CalendarControlTypeId: return L"Calendar";
    case UIA_CheckBoxControlTypeId: return L"CheckBox";
    case UIA_ComboBoxControlTypeId: return L"ComboBox";
    case UIA_CustomControlTypeId: return L"Custom";
    case UIA_DataGridControlTypeId: return L"DataGrid";
    case UIA_DataItemControlTypeId: return L"DataItem";
    case UIA_DocumentControlTypeId: return L"Document";
    case UIA_GroupControlTypeId: return L"Group";
    case UIA_HeaderControlTypeId: return L"Header";
    case UIA_HeaderItemControlTypeId: return L"HeaderItem";
    case UIA_HyperlinkControlTypeId: return L"Hyperlink";
    case UIA_ImageControlTypeId: return L"Image";
    case UIA_ListControlTypeId: return L"List";
    case UIA_ListItemControlTypeId: return L"ListItem";
    case UIA_EditControlTypeId: return L"Edit";
    case UIA_MenuControlTypeId: return L"Menu";
    case UIA_MenuBarControlTypeId: return L"MenuBar";
    case UIA_MenuItemControlTypeId: return L"MenuItem";
    case UIA_ScrollBarControlTypeId: return L"ScrollBar";
    case UIA_StatusBarControlTypeId: return L"StatusBar";
    case UIA_TabControlTypeId: return L"Tab";
    case UIA_TabItemControlTypeId: return L"TabItem";
    case UIA_TableControlTypeId: return L"Table";
    case UIA_TextControlTypeId: return L"Text";
    case UIA_ToolBarControlTypeId: return L"ToolBar";
    case UIA_ToolTipControlTypeId: return L"ToolTip";
    case UIA_TreeControlTypeId: return L"Tree";
    case UIA_TreeItemControlTypeId: return L"TreeItem";
    case UIA_PaneControlTypeId: return L"Pane";
    case UIA_WindowControlTypeId: return L"Window";
    default: return std::to_wstring(id);
    }
}

CONTROLTYPEID ControlTypeId(const std::wstring& name) {
    if (_wcsicmp(name.c_str(), L"Button") == 0) return UIA_ButtonControlTypeId;
    if (_wcsicmp(name.c_str(), L"CheckBox") == 0) return UIA_CheckBoxControlTypeId;
    if (_wcsicmp(name.c_str(), L"ComboBox") == 0) return UIA_ComboBoxControlTypeId;
    if (_wcsicmp(name.c_str(), L"Custom") == 0) return UIA_CustomControlTypeId;
    if (_wcsicmp(name.c_str(), L"DataGrid") == 0) return UIA_DataGridControlTypeId;
    if (_wcsicmp(name.c_str(), L"DataItem") == 0) return UIA_DataItemControlTypeId;
    if (_wcsicmp(name.c_str(), L"Document") == 0) return UIA_DocumentControlTypeId;
    if (_wcsicmp(name.c_str(), L"Edit") == 0) return UIA_EditControlTypeId;
    if (_wcsicmp(name.c_str(), L"Group") == 0) return UIA_GroupControlTypeId;
    if (_wcsicmp(name.c_str(), L"List") == 0) return UIA_ListControlTypeId;
    if (_wcsicmp(name.c_str(), L"ListItem") == 0) return UIA_ListItemControlTypeId;
    if (_wcsicmp(name.c_str(), L"Menu") == 0) return UIA_MenuControlTypeId;
    if (_wcsicmp(name.c_str(), L"MenuBar") == 0) return UIA_MenuBarControlTypeId;
    if (_wcsicmp(name.c_str(), L"MenuItem") == 0) return UIA_MenuItemControlTypeId;
    if (_wcsicmp(name.c_str(), L"Pane") == 0) return UIA_PaneControlTypeId;
    if (_wcsicmp(name.c_str(), L"Tab") == 0) return UIA_TabControlTypeId;
    if (_wcsicmp(name.c_str(), L"TabItem") == 0) return UIA_TabItemControlTypeId;
    if (_wcsicmp(name.c_str(), L"Text") == 0) return UIA_TextControlTypeId;
    if (_wcsicmp(name.c_str(), L"ToolBar") == 0) return UIA_ToolBarControlTypeId;
    if (_wcsicmp(name.c_str(), L"Tree") == 0) return UIA_TreeControlTypeId;
    if (_wcsicmp(name.c_str(), L"TreeItem") == 0) return UIA_TreeItemControlTypeId;
    if (_wcsicmp(name.c_str(), L"Window") == 0) return UIA_WindowControlTypeId;
    return 0;
}

struct UiaItem {
    IUIAutomationElement* element{};
    int depth{};
    std::wstring name;
    std::wstring automationId;
    std::wstring type;
    std::wstring className;
    std::wstring path;
    std::wstring value;
    std::wstring helpText;
    RECT rect{};
    bool enabled{};
    bool offscreen{};
    bool keyboardFocusable{};
    bool focused{};
    bool selected{};
    bool invokable{};
    bool editable{};
    int toggle = -1;
};

std::vector<UiaItem> DumpUia(HWND hwnd, const std::wstring& typeFilter = L"", int maxItems = 900) {
    std::vector<UiaItem> out;
    IUIAutomation* uia = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&uia)))) return out;
    IUIAutomationElement* root = nullptr;
    if (FAILED(uia->ElementFromHandle(hwnd, &root)) || !root) { uia->Release(); return out; }
    IUIAutomationCondition* cond = nullptr;
    CONTROLTYPEID wantedType = ControlTypeId(typeFilter);
    if (wantedType) {
        VARIANT value;
        VariantInit(&value);
        value.vt = VT_I4;
        value.lVal = wantedType;
        uia->CreatePropertyCondition(UIA_ControlTypePropertyId, value, &cond);
    } else {
        uia->CreateTrueCondition(&cond);
    }
    IUIAutomationElementArray* arr = nullptr;
    if (SUCCEEDED(root->FindAll(TreeScope_Descendants, cond, &arr)) && arr) {
        int n = 0;
        arr->get_Length(&n);
        for (int i = 0; i < n && i < maxItems; ++i) {
            IUIAutomationElement* e = nullptr;
            if (FAILED(arr->GetElement(i, &e)) || !e) continue;
            BSTR name = nullptr, id = nullptr, cls = nullptr, help = nullptr, valueText = nullptr;
            CONTROLTYPEID type = 0;
            RECT rect{};
            BOOL enabled = FALSE, offscreen = FALSE, keyboardFocusable = FALSE, focused = FALSE;
            e->get_CurrentName(&name);
            e->get_CurrentAutomationId(&id);
            e->get_CurrentControlType(&type);
            e->get_CurrentClassName(&cls);
            e->get_CurrentHelpText(&help);
            e->get_CurrentBoundingRectangle(&rect);
            e->get_CurrentIsEnabled(&enabled);
            e->get_CurrentIsOffscreen(&offscreen);
            e->get_CurrentIsKeyboardFocusable(&keyboardFocusable);
            e->get_CurrentHasKeyboardFocus(&focused);
            bool selected = false;
            bool invokable = false;
            bool editable = false;
            int toggle = -1;
            IUnknown* pattern = nullptr;
            if (SUCCEEDED(e->GetCurrentPattern(UIA_ValuePatternId, &pattern)) && pattern) {
                auto* value = static_cast<IUIAutomationValuePattern*>(pattern);
                value->get_CurrentValue(&valueText);
                BOOL readOnly = TRUE;
                if (SUCCEEDED(value->get_CurrentIsReadOnly(&readOnly))) editable = readOnly == FALSE;
                pattern->Release();
                pattern = nullptr;
            }
            if (SUCCEEDED(e->GetCurrentPattern(UIA_SelectionItemPatternId, &pattern)) && pattern) {
                auto* selection = static_cast<IUIAutomationSelectionItemPattern*>(pattern);
                BOOL isSelected = FALSE;
                if (SUCCEEDED(selection->get_CurrentIsSelected(&isSelected))) selected = isSelected != FALSE;
                pattern->Release();
                pattern = nullptr;
            }
            if (SUCCEEDED(e->GetCurrentPattern(UIA_InvokePatternId, &pattern)) && pattern) {
                invokable = true;
                pattern->Release();
                pattern = nullptr;
            }
            if (SUCCEEDED(e->GetCurrentPattern(UIA_TogglePatternId, &pattern)) && pattern) {
                ToggleState state;
                if (SUCCEEDED(static_cast<IUIAutomationTogglePattern*>(pattern)->get_CurrentToggleState(&state)))
                    toggle = static_cast<int>(state);
                pattern->Release();
            }
            std::wstring path = id ? std::wstring(id) : L"";
            out.push_back({e, 0, name ? name : L"", id ? id : L"", ControlTypeName(type),
                           cls ? cls : L"", path, valueText ? valueText : L"", help ? help : L"",
                           rect, enabled != FALSE, offscreen != FALSE, keyboardFocusable != FALSE,
                           focused != FALSE, selected, invokable, editable, toggle});
            if (name) SysFreeString(name);
            if (id) SysFreeString(id);
            if (cls) SysFreeString(cls);
            if (help) SysFreeString(help);
            if (valueText) SysFreeString(valueText);
        }
    }
    if (arr) arr->Release();
    if (cond) cond->Release();
    root->Release();
    uia->Release();
    return out;
}

void PrintUiaJson(const std::vector<UiaItem>& items) {
    std::cout << "[";
    for (size_t i = 0; i < items.size(); ++i) {
        if (i) std::cout << ",";
        const auto& x = items[i];
        std::cout << "{\"index\":" << i
                  << ",\"depth\":" << x.depth
                  << ",\"name\":" << J(Utf8(x.name))
                  << ",\"automationId\":" << J(Utf8(x.automationId))
                  << ",\"controlType\":" << J(Utf8(x.type))
                  << ",\"className\":" << J(Utf8(x.className))
                  << ",\"path\":" << J(Utf8(x.path))
                  << ",\"value\":" << J(Utf8(x.value))
                  << ",\"helpText\":" << J(Utf8(x.helpText))
                  << ",\"enabled\":" << (x.enabled ? "true" : "false")
                  << ",\"offscreen\":" << (x.offscreen ? "true" : "false")
                  << ",\"keyboardFocusable\":" << (x.keyboardFocusable ? "true" : "false")
                  << ",\"focused\":" << (x.focused ? "true" : "false")
                  << ",\"selected\":" << (x.selected ? "true" : "false")
                  << ",\"invokable\":" << (x.invokable ? "true" : "false")
                  << ",\"editable\":" << (x.editable ? "true" : "false")
                  << ",\"toggle\":" << x.toggle
                  << ",\"x\":" << x.rect.left << ",\"y\":" << x.rect.top
                  << ",\"width\":" << (x.rect.right - x.rect.left)
                  << ",\"height\":" << (x.rect.bottom - x.rect.top) << "}";
    }
    std::cout << "]";
}

bool InvokeElement(IUIAutomationElement* e) {
    if (!e) return false;
    IUnknown* p = nullptr;
    if (SUCCEEDED(e->GetCurrentPattern(UIA_InvokePatternId, &p)) && p) {
        auto* invoke = static_cast<IUIAutomationInvokePattern*>(p);
        HRESULT hr = invoke->Invoke();
        p->Release();
        return SUCCEEDED(hr);
    }
    if (SUCCEEDED(e->GetCurrentPattern(UIA_SelectionItemPatternId, &p)) && p) {
        auto* select = static_cast<IUIAutomationSelectionItemPattern*>(p);
        HRESULT hr = select->Select();
        p->Release();
        return SUCCEEDED(hr);
    }
    return false;
}

bool SetElementText(IUIAutomationElement* e, const std::wstring& text) {
    if (!e) return false;
    IUnknown* p = nullptr;
    if (FAILED(e->GetCurrentPattern(UIA_ValuePatternId, &p)) || !p) return false;
    auto* value = static_cast<IUIAutomationValuePattern*>(p);
    BSTR b = SysAllocString(text.c_str());
    HRESULT hr = value->SetValue(b);
    SysFreeString(b);
    p->Release();
    return SUCCEEDED(hr);
}

bool SendUnicodeText(const std::wstring& text) {
    if (text.empty()) return true;
    std::vector<INPUT> inputs;
    inputs.reserve(text.size() * 2);
    for (wchar_t ch : text) {
        if (ch == L'\n' || ch == L'\r') continue;
        INPUT down{};
        down.type = INPUT_KEYBOARD;
        down.ki.wScan = ch;
        down.ki.dwFlags = KEYEVENTF_UNICODE;
        inputs.push_back(down);
        INPUT up = down;
        up.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
        inputs.push_back(up);
    }
    if (inputs.empty()) return true;
    return SendInput((UINT)inputs.size(), inputs.data(), sizeof(INPUT)) == inputs.size();
}

bool PressVirtualKey(WORD key) {
    INPUT inputs[2]{};
    inputs[0].type = INPUT_KEYBOARD;
    inputs[0].ki.wVk = key;
    inputs[1].type = INPUT_KEYBOARD;
    inputs[1].ki.wVk = key;
    inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
    return SendInput(2, inputs, sizeof(INPUT)) == 2;
}

bool PressKeyChord(WORD modifier, WORD key) {
    if (!modifier) return PressVirtualKey(key);
    INPUT inputs[4]{};
    inputs[0].type = INPUT_KEYBOARD;
    inputs[0].ki.wVk = modifier;
    inputs[1].type = INPUT_KEYBOARD;
    inputs[1].ki.wVk = key;
    inputs[2].type = INPUT_KEYBOARD;
    inputs[2].ki.wVk = key;
    inputs[2].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[3].type = INPUT_KEYBOARD;
    inputs[3].ki.wVk = modifier;
    inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;
    return SendInput(4, inputs, sizeof(INPUT)) == 4;
}

UiaItem* FindUia(std::vector<UiaItem>& items, const std::wstring& id, const std::wstring& name) {
    for (auto& x : items)
        if ((!id.empty() && RegexMatch(x.automationId, id)) || (!name.empty() && RegexMatch(x.name, name))) return &x;
    return nullptr;
}

int ProductScore(const std::wstring& name) {
    std::wstring n = name;
    for (auto& c : n) c = (wchar_t)towlower(c);
    int score = 0;
    auto add = [&](const wchar_t* token, int value) { if (n.find(token) != std::wstring::npos) score = std::max(score, value); };
    add(L"enterprise", 100);
    add(L"expert", 96);
    add(L"professional plus", 92);
    add(L"platinum", 90);
    add(L"designer plus", 86);
    add(L"advanced", 82);
    add(L"professional", 78);
    add(L"designer", 70);
    add(L"capture and cis", 68);
    add(L"standard", 50);
    add(L"artist", 42);
    add(L"layout", 32);
    add(L"venture", 25);
    add(L"token", 15);
    // Router products use a different naming scale from PCB editors. Keep these
    // ordering rules product-family-specific so "Designer" does not beat a
    // higher-capacity Router license.
    add(L"pcb router 256u", 150);
    add(L"pcb router 6u", 140);
    add(L"router performance option", 130);
    add(L"router auto/interactive", 120);
    add(L"routing option", 110);
    add(L"specctra for orcad", 100);
    return score;
}

bool SavePng(HWND hwnd, const std::wstring& path) {
    RECT r = WindowRect(hwnd);
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0) return false;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);
    BOOL ok = PrintWindow(hwnd, mem, 2);
    if (!ok) BitBlt(mem, 0, 0, w, h, screen, r.left, r.top, SRCCOPY);
    SelectObject(mem, old);
    ReleaseDC(nullptr, screen);
    DeleteDC(mem);

    Bitmap image(w, h, PixelFormat32bppARGB);
    {
        Graphics g(&image);
        HDC gdc = g.GetHDC();
        HDC srcdc = CreateCompatibleDC(nullptr);
        HGDIOBJ old2 = SelectObject(srcdc, bmp);
        BitBlt(gdc, 0, 0, w, h, srcdc, 0, 0, SRCCOPY);
        SelectObject(srcdc, old2);
        DeleteDC(srcdc);
        g.ReleaseHDC(gdc);
    }
    DeleteObject(bmp);
    CLSID png{};
    CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png);
    return image.Save(path.c_str(), &png, nullptr) == Ok;
}

bool SaveScreenPng(HWND hwnd, const std::wstring& path) {
    RECT r = WindowRect(hwnd);
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0) return false;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);
    BOOL ok = BitBlt(mem, 0, 0, w, h, screen, r.left, r.top, SRCCOPY | CAPTUREBLT);
    SelectObject(mem, old);
    ReleaseDC(nullptr, screen);
    DeleteDC(mem);
    if (!ok) {
        DeleteObject(bmp);
        return false;
    }

    Bitmap image(w, h, PixelFormat32bppARGB);
    {
        Graphics g(&image);
        HDC gdc = g.GetHDC();
        HDC srcdc = CreateCompatibleDC(nullptr);
        HGDIOBJ old2 = SelectObject(srcdc, bmp);
        BitBlt(gdc, 0, 0, w, h, srcdc, 0, 0, SRCCOPY);
        SelectObject(srcdc, old2);
        DeleteDC(srcdc);
        g.ReleaseHDC(gdc);
    }
    DeleteObject(bmp);
    CLSID png{};
    CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png);
    return image.Save(path.c_str(), &png, nullptr) == Ok;
}

bool ClickBackground(HWND hwnd, int x, int y) {
    LPARAM lp = MAKELPARAM(x, y);
    PostMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, lp);
    PostMessageW(hwnd, WM_LBUTTONUP, 0, lp);
    return true;
}

bool ClickForeground(HWND hwnd, int x, int y) {
    SetForegroundWindow(hwnd);
    POINT p{ x, y };
    ClientToScreen(hwnd, &p);
    SetCursorPos(p.x, p.y);
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    return true;
}

bool ClickUiaElement(IUIAutomationElement* e, HWND hwnd, bool foreground) {
    if (!e) return false;
    RECT r{};
    if (FAILED(e->get_CurrentBoundingRectangle(&r))) return false;
    if (r.right <= r.left || r.bottom <= r.top) return false;
    POINT p{ (r.left + r.right) / 2, (r.top + r.bottom) / 2 };
    ScreenToClient(hwnd, &p);
    return foreground ? ClickForeground(hwnd, p.x, p.y) : ClickBackground(hwnd, p.x, p.y);
}

bool HitProcess(HWND owner, POINT point) {
    DWORD ownerPid = 0, hitPid = 0;
    GetWindowThreadProcessId(owner, &ownerPid);
    const HWND hit = WindowFromPoint(point);
    if (hit) GetWindowThreadProcessId(hit, &hitPid);
    return ownerPid && hitPid == ownerPid;
}

bool ClickManagedElement(const UiaItem& item, HWND owner, const RECT* viewport) {
    SetForegroundWindow(owner);
    for (int attempt = 0; attempt < 18; ++attempt) {
        RECT target{};
        if (FAILED(item.element->get_CurrentBoundingRectangle(&target))) return false;
        POINT point{(target.left + target.right) / 2, (target.top + target.bottom) / 2};
        if (item.type == L"Text" || item.type == L"Hyperlink") {
            point.x = target.left + std::min<LONG>(42, (target.right - target.left) / 2);
        }
        if ((!viewport || PtInRect(viewport, point)) && HitProcess(owner, point)) {
            ScreenToClient(owner, &point);
            return ClickForeground(owner, point.x, point.y);
        }
        if (!viewport) return false;
        const POINT scroll{(viewport->left + viewport->right) / 2,
                           (viewport->top + viewport->bottom) / 2};
        if (!HitProcess(owner, scroll)) return false;
        SetCursorPos(scroll.x, scroll.y);
        mouse_event(MOUSEEVENTF_WHEEL, 0, 0,
                    static_cast<DWORD>(point.y < viewport->top ? WHEEL_DELTA : -WHEEL_DELTA), 0);
        Sleep(160);
    }
    return false;
}

bool IsSelected(IUIAutomationElement* e) {
    if (!e) return false;
    IUnknown* p = nullptr;
    if (FAILED(e->GetCurrentPattern(UIA_SelectionItemPatternId, &p)) || !p) return false;
    auto* select = static_cast<IUIAutomationSelectionItemPattern*>(p);
    BOOL selected = FALSE;
    HRESULT hr = select->get_CurrentIsSelected(&selected);
    p->Release();
    return SUCCEEDED(hr) && selected;
}

void SendVirtualKey(WORD key) {
    keybd_event((BYTE)key, 0, 0, 0);
    keybd_event((BYTE)key, 0, KEYEVENTF_KEYUP, 0);
}

bool SelectWithKeyboard(IUIAutomationElement* e, HWND owner, int itemOrdinal) {
    if (!e || itemOrdinal < 0) return false;
    SetForegroundWindow(owner);
    if (FAILED(e->SetFocus())) return false;
    Sleep(80);
    SendVirtualKey(VK_HOME);
    Sleep(60);
    for (int i = 0; i < itemOrdinal; ++i) {
        SendVirtualKey(VK_DOWN);
        Sleep(15);
    }
    Sleep(100);
    return IsSelected(e);
}

bool SelectElement(IUIAutomationElement* e, HWND owner, bool foreground, int itemOrdinal) {
    if (!e) return false;

    // MFC custom list controls can report SelectionItemPattern success without
    // actually changing the highlighted row. For #32770 dialogs, keyboard
    // navigation from Home to the live enumerated ordinal is deterministic.
    if (ClassName(owner) == L"#32770" && SelectWithKeyboard(e, owner, itemOrdinal))
        return true;

    // Native list controls generally honor SelectionItemPattern. Prefer it
    // because it is independent of DPI, scrolling and window size.
    IUnknown* p = nullptr;
    if (SUCCEEDED(e->GetCurrentPattern(UIA_SelectionItemPatternId, &p)) && p) {
        auto* select = static_cast<IUIAutomationSelectionItemPattern*>(p);
        HRESULT hr = select->Select();
        p->Release();
        if (SUCCEEDED(hr)) {
            Sleep(120);
            if (IsSelected(e)) return true;
        }
    }

    if (SUCCEEDED(e->GetCurrentPattern(UIA_LegacyIAccessiblePatternId, &p)) && p) {
        auto* legacy = static_cast<IUIAutomationLegacyIAccessiblePattern*>(p);
        HRESULT hr = legacy->DoDefaultAction();
        p->Release();
        if (SUCCEEDED(hr)) {
            Sleep(120);
            if (IsSelected(e)) return true;
        }
    }

    // Last resort: click the live UIA bounding rectangle. This remains
    // resolution-independent; no saved screen coordinates are used.
    if (!ClickUiaElement(e, owner, foreground)) return false;
    Sleep(120);
    return IsSelected(e);
}

bool SelectMfcProduct(HWND hwnd, const std::wstring& itemText, bool highest,
                      std::wstring* selectedName = nullptr) {
    HWND list = nullptr;
    EnumChildWindows(hwnd, [](HWND h, LPARAM lp) -> BOOL {
        wchar_t cls[128]{};
        GetClassNameW(h, cls, 128);
        if (_wcsicmp(cls, L"ListBox") == 0) { *reinterpret_cast<HWND*>(lp) = h; return FALSE; }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&list));
    if (!list) return false;
    LRESULT idx = -1;
    std::wstring chosen;
    if (highest) {
        int bestScore = -1;
        int count = (int)SendMessageW(list, LB_GETCOUNT, 0, 0);
        for (int i = 0; i < count; ++i) {
            int len = (int)SendMessageW(list, LB_GETTEXTLEN, (WPARAM)i, 0);
            if (len <= 0) continue;
            std::wstring item(len + 1, L'\0');
            SendMessageW(list, LB_GETTEXT, (WPARAM)i, (LPARAM)item.data());
            item.resize(wcslen(item.c_str()));
            if (!itemText.empty() && !RegexMatch(item, itemText)) continue;
            int score = ProductScore(item);
            if (score > bestScore) { bestScore = score; idx = i; chosen = item; }
        }
    } else {
        idx = SendMessageW(list, LB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)itemText.c_str());
        if (idx < 0) idx = SendMessageW(list, LB_FINDSTRING, (WPARAM)-1, (LPARAM)itemText.c_str());
        if (idx >= 0) {
            int len = (int)SendMessageW(list, LB_GETTEXTLEN, (WPARAM)idx, 0);
            if (len > 0) {
                chosen.resize(len + 1, L'\0');
                SendMessageW(list, LB_GETTEXT, (WPARAM)idx, (LPARAM)chosen.data());
                chosen.resize(wcslen(chosen.c_str()));
            }
        }
    }
    if (idx < 0) return false;
    SendMessageW(list, LB_SETCURSEL, (WPARAM)idx, 0);
    DWORD_PTR ignored = 0;
    SendMessageTimeoutW(hwnd, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(list), LBN_SELCHANGE),
                        reinterpret_cast<LPARAM>(list), SMTO_ABORTIFHUNG, 1500, &ignored);
    HWND button = nullptr;
    EnumChildWindows(hwnd, [](HWND h, LPARAM lp) -> BOOL {
        wchar_t cls[128]{}, txt[256]{};
        GetClassNameW(h, cls, 128);
        GetWindowTextW(h, txt, 256);
        if (_wcsicmp(cls, L"Button") == 0 &&
            (wcsstr(txt, L"Select") || wcsstr(txt, L"OK") || wcsstr(txt, L"确定"))) {
            *reinterpret_cast<HWND*>(lp) = h;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&button));
    if (!button || !IsWindowEnabled(button) || !PostMessageW(button, BM_CLICK, 0, 0))
        return false;
    if (selectedName) *selectedName = chosen;
    return true;
}


std::vector<std::wstring> ArgValues(const std::vector<std::wstring>& args, const std::wstring& name) {
    std::vector<std::wstring> out;
    for (size_t i = 0; i + 1 < args.size(); ++i)
        if (_wcsicmp(args[i].c_str(), name.c_str()) == 0) out.push_back(args[i + 1]);
    return out;
}

std::wstring QuoteArg(const std::wstring& arg) {
    if (arg.empty()) return L"\"\"";
    if (arg.find_first_of(L" \t\"") == std::wstring::npos) return arg;
    std::wstring out = L"\"";
    size_t backslashes = 0;
    for (wchar_t c : arg) {
        if (c == L'\\') {
            ++backslashes;
        } else if (c == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
            backslashes = 0;
        } else {
            out.append(backslashes, L'\\');
            backslashes = 0;
            out.push_back(c);
        }
    }
    out.append(backslashes * 2, L'\\');
    out.push_back(L'"');
    return out;
}

bool SelectProductOnWindow(HWND hwnd, const std::wstring& itemText, bool highest, bool foreground,
                           std::wstring* selectedName = nullptr) {
    if (!hwnd) return false;
    if (foreground && ClassName(hwnd) == L"#32770" &&
        SelectMfcProduct(hwnd, itemText, highest, selectedName)) return true;
    bool ok = false;
    auto items = DumpUia(hwnd);
    UiaItem* target = nullptr;
    if (highest) {
        int best = -1;
        for (auto& x : items) {
            if (x.type != L"ListItem") continue;
            if (!itemText.empty() && !RegexMatch(x.name, itemText)) continue;
            int score = ProductScore(x.name);
            if (score > best) { best = score; target = &x; }
        }
    } else {
        for (auto& x : items) {
            if (x.type == L"ListItem" && (RegexMatch(x.name, itemText) || x.name == itemText)) {
                target = &x;
                break;
            }
        }
    }
    if (target) {
        int ordinal = 0;
        int targetOrdinal = -1;
        for (auto& x : items) {
            if (x.type != L"ListItem") continue;
            if (&x == target) targetOrdinal = ordinal;
            ++ordinal;
        }
        ok = SelectElement(target->element, hwnd, foreground, targetOrdinal);
        if (ok && selectedName) *selectedName = target->name;
    }
    if (!ok) ok = SelectMfcProduct(hwnd, itemText, highest, selectedName);
    if (ok) {
        Sleep(250);
        if (!IsWindow(hwnd)) {
            for (auto& e : items) e.element->Release();
            return true;
        }
        const auto confirm = [&]() {
            auto buttons = DumpUia(hwnd, L"Button");
            bool confirmed = false;
            for (auto& button : buttons) {
                if (!button.enabled || button.offscreen ||
                    !RegexMatch(button.name, L"^(OK|Select|确定|确认)(\\s|\\(|$)")) continue;
                confirmed = (foreground && ClickManagedElement(button, hwnd, nullptr)) ||
                            InvokeElement(button.element);
                if (confirmed) break;
            }
            for (auto& button : buttons) button.element->Release();
            return confirmed;
        };
        ok = confirm();
        if (!ok && target && ClickManagedElement(*target, hwnd, nullptr)) {
            Sleep(180);
            ok = confirm();
        }
        if (!ok) ok = SelectMfcProduct(hwnd, itemText, highest, selectedName);
    }
    for (auto& e : items) e.element->Release();
    return ok;
}

std::vector<std::wstring> SplitPath(const std::wstring& path) {
    std::vector<std::wstring> parts;
    std::wstring current;
    for (wchar_t c : path) {
        if (c == L'/') {
            if (!current.empty()) parts.push_back(current);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) parts.push_back(current);
    return parts;
}

bool ClickMenuItemByName(HWND hwnd, const std::wstring& name, HANDLE job = nullptr) {
    std::vector<HWND> windows{hwnd};
    for (auto& row : EnumTopWindows()) {
        if (row.visible && row.hwnd != hwnd && (!job || ProcessInJob(row.pid, job)))
            windows.push_back(row.hwnd);
    }
    for (HWND window : windows) {
        auto items = DumpUia(window, L"MenuItem", 4000);
        UiaItem* target = nullptr;
        for (auto& x : items) {
            if (!x.offscreen && RegexMatch(x.name, name)) {
                target = &x;
                break;
            }
        }
        bool ok = false;
        if (target) {
            target->element->SetFocus();
            ok = job ? ClickManagedElement(*target, window, nullptr)
                     : ClickUiaElement(target->element, window, true);
            if (!ok) ok = InvokeElement(target->element);
        }
        for (auto& e : items) e.element->Release();
        if (ok) {
            Sleep(220);
            return true;
        }
    }
    return false;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    GdiplusStartupInput gdiInput;
    ULONG_PTR gdiToken = 0;
    GdiplusStartup(&gdiToken, &gdiInput, nullptr);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    std::vector<std::wstring> args;
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
    auto cmd = args.empty() ? L"" : args[0];
    auto rows = EnumTopWindows();
    int code = 0;

    try {
        const auto jobName = ArgValue(args, L"--job");
        JobHandle job;
        if (!jobName.empty()) {
            const DWORD access = cmd == L"launch" || cmd == L"adopt-companion"
                ? JOB_OBJECT_ASSIGN_PROCESS | JOB_OBJECT_QUERY : JOB_OBJECT_QUERY;
            job.handle = OpenJobObjectW(access, FALSE, jobName.c_str());
            if (!job.handle) throw std::runtime_error("managed desktop job is unavailable");
            const HWND target = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            if (target) {
                DWORD pid = 0;
                GetWindowThreadProcessId(target, &pid);
                if (!ProcessInJob(pid, job.handle))
                    throw std::runtime_error("window is outside the managed desktop job");
            }
        }
        if (cmd == L"companion-baseline") {
            const auto exe = ArgValue(args, L"--exe");
            if (exe.empty()) throw std::runtime_error("companion image path is required");
            FILETIME now{};
            GetSystemTimeAsFileTime(&now);
            std::cout << "{\"existing\":" << (CompanionAlreadyRunning(exe) ? "true" : "false")
                      << ",\"start\":\"" << FileTimeNumber(now) << "\"}";
        } else if (cmd == L"adopt-companion") {
            const auto exe = ArgValue(args, L"--exe");
            const auto title = ArgValue(args, L"--title");
            const auto start = ArgLong(args, L"--start", 0);
            if (!job.handle || exe.empty() || title.empty() || start <= 0)
                throw std::runtime_error("companion adoption needs a job, executable, title, and baseline");
            const WindowRow* selected = nullptr;
            JobHandle process;
            for (const auto& row : rows) {
                if (!row.visible || !SameDesktopSession(row.pid) || !RegexMatch(row.title, title))
                    continue;
                JobHandle candidate;
                candidate.handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_SET_QUOTA |
                                               PROCESS_TERMINATE, FALSE, row.pid);
                FILETIME created{}, exited{}, kernel{}, user{};
                if (!candidate.handle || !SameProcessImage(candidate.handle, exe) ||
                    !GetProcessTimes(candidate.handle, &created, &exited, &kernel, &user) ||
                    FileTimeNumber(created) < static_cast<unsigned long long>(start)) continue;
                if (selected && selected->pid != row.pid)
                    throw std::runtime_error("more than one new Cadence companion is visible");
                if (selected) continue;
                selected = &row;
                process.handle = candidate.handle;
                candidate.handle = nullptr;
            }
            if (selected) {
                if (!ProcessInJob(selected->pid, job.handle) &&
                    !AssignProcessToJobObject(job.handle, process.handle))
                    throw std::runtime_error("cannot place the new Cadence companion in the managed job");
                PrintWindowJson(*selected);
            } else {
                std::cout << "{}";
            }
        } else if (cmd == L"list-windows") {
            auto filter = ArgValue(args, L"--filter");
            std::cout << "[";
            bool first = true;
            for (auto& r : rows) {
                if (job.handle && !ProcessInJob(r.pid, job.handle)) continue;
                if (!filter.empty() && !RegexMatch(r.title, filter) && !RegexMatch(r.process, filter)) continue;
                if (!first) std::cout << ",";
                first = false;
                PrintWindowJson(r);
            }
            std::cout << "]";
        } else if (cmd == L"find-window") {
            auto title = ArgValue(args, L"--title");
            auto proc = ArgValue(args, L"--process");
            auto wait_ms = ArgLong(args, L"--wait-ms", 0);
            const ULONGLONG deadline = GetTickCount64() + (ULONGLONG)(wait_ms > 0 ? wait_ms : 0);
            WindowRow* found = nullptr;
            do {
                rows = EnumTopWindows();
                for (auto& r : rows) {
                    if (!RegexMatch(r.title, title) || (!proc.empty() && !RegexMatch(r.process, proc))) continue;
                    if (!found || (r.visible && !found->visible)) found = &r;
                }
                if (found || wait_ms <= 0 || GetTickCount64() >= deadline) break;
                Sleep(200);
            } while (true);
            if (!found) { std::cerr << "window not found"; code = 2; }
            else PrintWindowJson(*found);
        } else if (cmd == L"capture") {
            auto hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            auto out = ArgValue(args, L"--out");
            auto source = ArgValue(args, L"--source", L"window");
            bool ok = source == L"screen" ? SaveScreenPng(hwnd, out) : SavePng(hwnd, out);
            if (!hwnd || out.empty() || !ok) { std::cerr << "capture failed"; code = 3; }
            else std::cout << Utf8(out);
        } else if (cmd == L"click") {
            auto hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            auto unit = ArgValue(args, L"--unit", L"normalized");
            double xv = _wtof(ArgValue(args, L"--x", L"0").c_str());
            double yv = _wtof(ArgValue(args, L"--y", L"0").c_str());
            if (unit == L"screen") {
                SetForegroundWindow(hwnd);
                SetCursorPos((int)std::lround(xv), (int)std::lround(yv));
                mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
                Sleep(30);
                mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
                std::cout << "clicked screen=" << xv << "," << yv;
                CoUninitialize();
                GdiplusShutdown(gdiToken);
                return 0;
            }
            RECT client{};
            GetClientRect(hwnd, &client);
            int x = unit == L"client"
                ? (int)std::lround(xv)
                : (int)std::lround(xv * (client.right - client.left));
            int y = unit == L"client"
                ? (int)std::lround(yv)
                : (int)std::lround(yv * (client.bottom - client.top));
            auto mode = ArgValue(args, L"--mode", L"background");
            if (!hwnd || !(mode == L"foreground" ? ClickForeground(hwnd, x, y) : ClickBackground(hwnd, x, y))) { code = 3; }
            else std::cout << "clicked client=" << x << "," << y << " unit=" << Utf8(unit);
        } else if (cmd == L"type") {
            auto hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            auto text = ArgValue(args, L"--text");
            if (!hwnd || !SetForegroundWindow(hwnd) || !SendUnicodeText(text)) {
                code = 3;
                std::cerr << "type failed";
            } else std::cout << "typed";
        } else if (cmd == L"press-key") {
            auto hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            auto key = (WORD)ArgLong(args, L"--key", 13);
            auto modifier = (WORD)ArgLong(args, L"--modifier", 0);
            if (!hwnd || !SetForegroundWindow(hwnd) || !PressKeyChord(modifier, key)) {
                code = 3;
                std::cerr << "key failed";
            } else std::cout << "key-pressed";
        } else if (cmd == L"dialog-text") {
            auto hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            std::wstring text = WindowText(hwnd);
            EnumChildWindows(hwnd, [](HWND h, LPARAM lp) -> BOOL {
                auto* s = reinterpret_cast<std::wstring*>(lp);
                auto t = WindowText(h);
                if (!t.empty()) { if (!s->empty()) *s += L"\n"; *s += t; }
                return TRUE;
            }, reinterpret_cast<LPARAM>(&text));
            std::cout << Utf8(text);
        } else if (cmd == L"uia-dump") {
            auto hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            auto type = ArgValue(args, L"--type");
            int maxItems = (int)ArgLong(args, L"--max", 900);
            auto items = DumpUia(hwnd, type, maxItems);
            PrintUiaJson(items);
            for (auto& x : items) x.element->Release();
        } else if (cmd == L"uia-invoke") {
            auto hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            auto name = ArgValue(args, L"--name");
            auto id = ArgValue(args, L"--id");
            auto items = DumpUia(hwnd);
            auto* x = FindUia(items, id, name);
            if (!x || !InvokeElement(x->element)) { code = 2; std::cerr << "uia target not found"; }
            else PrintUiaJson({*x});
            for (auto& e : items) e.element->Release();
        } else if (cmd == L"uia-click") {
            auto hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            auto name = ArgValue(args, L"--name");
            auto id = ArgValue(args, L"--id");
            auto type = ArgValue(args, L"--type");
            auto path = ArgValue(args, L"--path");
            auto afterId = ArgValue(args, L"--after-id");
            auto scrollWithin = ArgValue(args, L"--scroll-within");
            auto editableArg = ArgValue(args, L"--editable");
            int wantedIndex = (int)ArgLong(args, L"--index", -1);
            bool foreground = ArgValue(args, L"--mode", L"background") == L"foreground";
            const bool pointerOnly = ArgValue(args, L"--mouse", L"false") == L"true";
            bool includeOffscreen = ArgValue(args, L"--include-offscreen", L"false") == L"true";
            auto items = DumpUia(hwnd, type, 2500);
            UiaItem* target = nullptr;
            int start = 0;
            if (!afterId.empty()) {
                for (int i = 0; i < (int)items.size(); ++i) {
                    if (!RegexMatch(items[i].automationId, afterId)) continue;
                    start = i + 1;
                    for (int j = start; j < (int)items.size() && j <= start + 8; ++j) {
                        auto& candidate = items[j];
                        if (candidate.offscreen || !candidate.editable) continue;
                        if (!type.empty() && !RegexMatch(candidate.type, type)) continue;
                        target = &candidate;
                        break;
                    }
                    break;
                }
            }
            for (int i = start; !target && i < (int)items.size(); ++i) {
                if (!afterId.empty()) break;
                auto& x = items[i];
                if (wantedIndex >= 0 && i != wantedIndex) continue;
                if (!includeOffscreen && x.offscreen) continue;
                if (job.handle && !x.enabled) continue;
                if (!id.empty() && !RegexMatch(x.automationId, id)) continue;
                if (!name.empty() && !RegexMatch(x.name, name)) continue;
                if (!type.empty() && !RegexMatch(x.type, type)) continue;
                if (!path.empty() && !RegexMatch(x.path, path)) continue;
                if (!editableArg.empty() && (editableArg == L"true") != x.editable) continue;
                if (wantedIndex < 0 && id.empty() && name.empty() && type.empty() && path.empty()) continue;
                target = &x;
                break;
            }
            bool ok = false;
            if (target) {
                const RECT* viewport = nullptr;
                auto scroll = scrollWithin.empty() ? std::vector<UiaItem>{} : DumpUia(hwnd, L"", 4000);
                for (auto& candidate : scroll) {
                    if (!candidate.offscreen && RegexMatch(candidate.automationId, scrollWithin)) {
                        viewport = &candidate.rect;
                        break;
                    }
                }
                target->element->SetFocus();
                if (job.handle && (pointerOnly || target->type == L"Text" || target->type == L"Hyperlink" ||
                                   target->type == L"MenuItem")) {
                    ok = ClickManagedElement(*target, hwnd, viewport);
                } else if (target->type == L"MenuItem") {
                    // Menus in Qt/MFC hosts often advertise InvokePattern but require
                    // a real pointer click to open their popup.
                    ok = ClickUiaElement(target->element, hwnd, true);
                } else if (target->type == L"ListItem") {
                    InvokeElement(target->element);
                    ok = IsSelected(target->element);
                    if (!ok) ok = job.handle ? ClickManagedElement(*target, hwnd, viewport)
                                             : ClickUiaElement(target->element, hwnd, true);
                } else {
                    ok = InvokeElement(target->element);
                    if (!ok) ok = job.handle ? ClickManagedElement(*target, hwnd, viewport)
                                             : ClickUiaElement(target->element, hwnd, foreground);
                }
                for (auto& e : scroll) e.element->Release();
            }
            if (!ok) { code = 2; std::cerr << "uia click target not found or click failed"; }
            else PrintUiaJson(target ? std::vector<UiaItem>{*target} : std::vector<UiaItem>{});
            for (auto& e : items) e.element->Release();
        } else if (cmd == L"uia-set-text") {
            auto hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            auto name = ArgValue(args, L"--name");
            auto id = ArgValue(args, L"--id");
            auto text = ArgValue(args, L"--text");
            auto type = ArgValue(args, L"--type");
            auto items = DumpUia(hwnd, type);
            auto* target = job.handle ? nullptr : FindUia(items, id, name);
            if (job.handle) {
                for (auto& item : items) {
                    if (item.enabled && item.editable && !item.offscreen &&
                        RegexMatch(item.automationId, id) && RegexMatch(item.name, name)) {
                        target = &item;
                        break;
                    }
                }
            }
            if (!target || !SetElementText(target->element, text)) { code = 2; std::cerr << "uia text target not found"; }
            else PrintUiaJson({*target});
            for (auto& e : items) e.element->Release();
        } else if (cmd == L"uia-select") {
            auto hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            auto listId = ArgValue(args, L"--list-id", L"productsList");
            auto itemText = ArgValue(args, L"--item");
            auto button = ArgValue(args, L"--button", L"OK|确定");
            auto items = DumpUia(hwnd);
            UiaItem* list = FindUia(items, listId, L"");
            UiaItem* target = nullptr;
            if (list) {
                // The flat UIA list is ordered; select the nearest ListItem after the list with matching name.
                bool inList = false;
                for (auto& x : items) {
                    if (&x == list) { inList = true; continue; }
                    if (inList && x.type == L"List" && x.automationId != list->automationId) break;
                    if (inList && x.type == L"ListItem" && RegexMatch(x.name, itemText)) { target = &x; break; }
                }
            }
            if (!target) target = FindUia(items, L"", itemText);
            bool ok = target && InvokeElement(target->element);
            if (ok) {
                Sleep(180);
                auto buttons = DumpUia(hwnd);
                UiaItem* okButton = nullptr;
                for (auto& x : buttons) if (x.type == L"Button" && RegexMatch(x.name, button) && x.enabled) { okButton = &x; break; }
                if (okButton) ok = InvokeElement(okButton->element);
                for (auto& e : buttons) e.element->Release();
            }
            if (!ok) { code = 2; std::cerr << "uia list item or button not found"; }
            else PrintUiaJson({*target});
            for (auto& e : items) e.element->Release();
        } else if (cmd == L"select-product") {
            HWND hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            auto itemText = ArgValue(args, L"--item");
            auto mode = ArgValue(args, L"--mode", L"background");
            auto highest = ArgValue(args, L"--highest", L"false") == L"true";
            auto title = ArgValue(args, L"--title", L"Product Selection|Product Choices|产品");
            auto pid = ArgLong(args, L"--pid", 0);
            auto waitMs = ArgLong(args, L"--wait-ms", 0);
            const ULONGLONG deadline =
                GetTickCount64() + (ULONGLONG)(waitMs > 0 ? waitMs : 0);
            bool ok = false;
            std::wstring selectedName;
            do {
                HWND target = hwnd;
                if (!target) {
                    auto windows = EnumTopWindows();
                    WindowRow* best = nullptr;
                    bool bestIsDialog = false;
                    for (auto& row : windows) {
                        if (!row.visible) continue;
                        if (job.handle && !ProcessInJob(row.pid, job.handle)) continue;
                        if (pid > 0 && (long long)row.pid != pid) continue;
                        if (!RegexMatch(row.title, title)) continue;
                        const bool dialog =
                            _wcsicmp(row.cls.c_str(), L"#32770") == 0 ||
                            RegexMatch(row.title, L"product (selection|choice)s?|产品选择");
                        if (!best || (dialog && !bestIsDialog)) {
                            best = &row;
                            bestIsDialog = dialog;
                        }
                    }
                    if (best) target = best->hwnd;
                }
                if (target) {
                    ok = SelectProductOnWindow(target, itemText, highest,
                                               mode == L"foreground", &selectedName);
                }
                if (ok) break;
                if (waitMs <= 0 || GetTickCount64() >= deadline) break;
                Sleep(200);
            } while (true);
            if (!ok) {
                code = 2;
                std::cerr << "product item not found";
            } else {
                UiaItem picked{};
                picked.name = selectedName;
                PrintUiaJson(std::vector<UiaItem>{picked});
            }
        } else if (cmd == L"probe") {
            DWORD session = 0;
            ProcessIdToSessionId(GetCurrentProcessId(), &session);
            HDESK desk = OpenInputDesktop(0, FALSE, GENERIC_READ);
            bool interactive = desk != nullptr;
            if (desk) CloseDesktop(desk);
            std::cout << "{\"ok\":true,\"interactive\":" << (interactive ? "true" : "false")
                      << ",\"session\":" << session << ",\"pid\":" << GetCurrentProcessId() << "}";
        } else if (cmd == L"launch") {
            auto exe = ArgValue(args, L"--exe");
            auto cwd = ArgValue(args, L"--cwd");
            auto waitTitle = ArgValue(args, L"--wait-title");
            auto productDialog = ArgValue(args, L"--product-dialog");
            auto strategy = ArgValue(args, L"--product-strategy", L"highest");
            auto licenseEvidence = ArgValue(args, L"--license-evidence");
            auto requiredProduct = ArgValue(args, L"--required-product");
            const bool foregroundProducts = ArgValue(args, L"--foreground-products", L"false") == L"true";
            auto startupDialog = ArgValue(args, L"--startup-dialog");
            auto startupButton = ArgValue(args, L"--startup-button");
            auto startupFailure = ArgValue(args, L"--startup-failure-dialog");
            auto timeoutMs = ArgLong(args, L"--timeout-ms", 120000);
            auto extra = ArgValues(args, L"--args");
            if (exe.empty()) { std::cerr << "launch needs --exe"; code = 2; }
            else {
                std::wstring cmdline = QuoteArg(exe);
                for (auto& item : extra) cmdline += L" " + QuoteArg(item);
                STARTUPINFOW si{};
                si.cb = sizeof(si);
                PROCESS_INFORMATION pi{};
                if (!CreateProcessW(job.handle ? exe.c_str() : nullptr, cmdline.data(), nullptr, nullptr, FALSE,
                                    job.handle ? CREATE_SUSPENDED : 0, nullptr,
                                    cwd.empty() ? nullptr : cwd.c_str(), &si, &pi)) {
                    std::cerr << "CreateProcess failed " << GetLastError();
                    code = 3;
                } else if (job.handle &&
                           (!AssignProcessToJobObject(job.handle, pi.hProcess) ||
                            ResumeThread(pi.hThread) == (DWORD)-1)) {
                    TerminateProcess(pi.hProcess, 1);
                    CloseHandle(pi.hThread);
                    CloseHandle(pi.hProcess);
                    std::cerr << "could not start a process in the managed desktop job";
                    code = 5;
                } else {
                    CloseHandle(pi.hThread);
                    const ULONGLONG deadline = GetTickCount64() + (ULONGLONG)(timeoutMs > 1000 ? timeoutMs : 1000);
                    HWND mainHwnd = nullptr;
                    WindowRow mainRow{};
                    bool selected = false;
                    bool exited = false;
                    bool pendingChoice = false;
                    HWND crashDialog = nullptr;
                    std::wstring selectedName;
                    const auto separator = exe.find_last_of(L"\\/");
                    const auto image = exe.substr(separator == std::wstring::npos ? 0 : separator + 1);
                    while (GetTickCount64() < deadline) {
                        exited = WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0;
                        if (exited) {
                            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
                            if (!job.handle ||
                                !QueryInformationJobObject(job.handle, JobObjectBasicAccountingInformation,
                                                           &accounting, sizeof(accounting), nullptr) ||
                                accounting.ActiveProcesses == 0) break;
                        }
                        auto current = EnumTopWindows();
                        if (job.handle && !startupFailure.empty()) {
                            for (const auto& row : current) {
                                if (row.visible && ProcessInJob(row.pid, job.handle) &&
                                    RegexMatch(row.title, startupFailure)) {
                                    crashDialog = row.hwnd;
                                    break;
                                }
                            }
                            if (crashDialog) break;
                        }
                        if (job.handle && !startupDialog.empty() && !startupButton.empty()) {
                            for (const auto& row : current) {
                                if (!row.visible || !ProcessInJob(row.pid, job.handle) ||
                                    !RegexMatch(row.title, startupDialog)) continue;
                                auto controls = DumpUia(row.hwnd, L"Button");
                                for (const auto& control : controls) {
                                    if (control.enabled && !control.offscreen && RegexMatch(control.name, startupButton)) {
                                        InvokeElement(control.element);
                                        break;
                                    }
                                }
                                for (auto& control : controls) control.element->Release();
                            }
                        }
                        bool product_dialog_visible = false;
                        if (!productDialog.empty() && !selected) {
                            for (auto& r : current) {
                                if (!r.visible ||
                                    (job.handle && !ProcessInJob(r.pid, job.handle))) continue;
                                if (!RegexMatch(r.title, productDialog)) continue;
                                product_dialog_visible = true;
                                bool highest = _wcsicmp(strategy.c_str(), L"highest") == 0;
                                selected = SelectProductOnWindow(
                                    r.hwnd, highest ? requiredProduct : strategy, highest, foregroundProducts,
                                    &selectedName);
                                if (selected) { product_dialog_visible = false; break; }
                            }
                        }
                        pendingChoice = product_dialog_visible;
                        for (auto& r : current) {
                            const bool correctProcess = r.pid == pi.dwProcessId ||
                                (job.handle && _wcsicmp(r.process.c_str(), image.c_str()) == 0 &&
                                 ProcessInJob(r.pid, job.handle));
                            if (!r.visible || !correctProcess) continue;
                            if (waitTitle.empty() || !RegexMatch(r.title, waitTitle)) continue;
                            if (!productDialog.empty() && RegexMatch(r.title, productDialog)) continue;
                            mainHwnd = r.hwnd;
                            mainRow = r;
                            break;
                        }
                        const bool verifiedTitle = !job.handle || licenseEvidence.empty() ||
                                                   RegexMatch(mainRow.title, licenseEvidence);
                        if (mainHwnd && !product_dialog_visible && (selected || verifiedTitle)) break;
                        Sleep(250);
                    }
                    if (crashDialog) {
                        std::cout << "{\"ok\":false,\"startupCrash\":true,\"handle\":"
                                  << (long long)(intptr_t)crashDialog << "}";
                    } else if (job.handle && (pendingChoice || mainHwnd) &&
                        (pendingChoice || (!licenseEvidence.empty() && !selected &&
                                           !RegexMatch(mainRow.title, licenseEvidence)))) {
                        std::cout << "{\"ok\":false,\"licenseVerified\":false,"
                                     "\"handle\":" << (long long)(intptr_t)mainHwnd << "}";
                    } else if (mainHwnd) {
                        std::cout << "{\"ok\":true,\"handle\":" << (long long)(intptr_t)mainHwnd
                                  << ",\"pid\":" << mainRow.pid
                                  << ",\"selectedProduct\":" << J(Utf8(selectedName))
                                  << ",\"licenseVerified\":" << (selected || !licenseEvidence.empty()
                                                                      ? "true" : "false")
                                  << ",\"title\":" << J(Utf8(mainRow.title))
                                  << ",\"processName\":" << J(Utf8(mainRow.process)) << "}";
                    } else if (exited) {
                        DWORD exitCode = 0;
                        GetExitCodeProcess(pi.hProcess, &exitCode);
                        std::cerr << "process exited before a window appeared, exit=" << exitCode;
                        code = 4;
                    } else {
                        std::cerr << "main window not found";
                        code = 2;
                    }
                    CloseHandle(pi.hProcess);
                }
            }
        } else if (cmd == L"click-menu") {
            auto hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            auto path = ArgValue(args, L"--path");
            if (!hwnd || path.empty()) { std::cerr << "click-menu needs --hwnd and --path"; code = 2; }
            else {
                int clicked = 0;
                bool ok = true;
                for (auto& part : SplitPath(path)) {
                    if (part.empty()) continue;
                    if (!ClickMenuItemByName(hwnd, part, job.handle)) { ok = false; break; }
                    ++clicked;
                }
                if (!ok) { std::cerr << "menu item not found"; code = 2; }
                else std::cout << "{\"clicked\":" << clicked << "}";
            }
        } else if (cmd == L"close-window") {
            auto hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            if (!hwnd || !PostMessageW(hwnd, WM_CLOSE, 0, 0)) { std::cerr << "close failed"; code = 2; }
            else std::cout << "closed";
        } else if (cmd == L"focus-window") {
            auto hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            if (!hwnd) { code = 2; std::cerr << "focus failed"; }
            else {
                ShowWindow(hwnd, SW_RESTORE);
                SetForegroundWindow(hwnd);
                std::cout << "focused";
            }
        } else if (cmd == L"children") {
            auto hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            HWND current = nullptr;
            std::cout << "[";
            bool first = true;
            while ((current = FindWindowExW(hwnd, current, nullptr, nullptr)) != nullptr) {
                if (!first) std::cout << ",";
                first = false;
                RECT r = WindowRect(current);
                std::cout << "{\"handle\":" << (long long)reinterpret_cast<intptr_t>(current)
                          << ",\"class\":" << J(Utf8(ClassName(current)))
                          << ",\"text\":" << J(Utf8(WindowText(current)))
                          << ",\"x\":" << r.left << ",\"y\":" << r.top
                          << ",\"width\":" << (r.right-r.left) << ",\"height\":" << (r.bottom-r.top) << "}";
            }
            std::cout << "]";
        } else if (cmd == L"set-child-text") {
            auto hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            auto text = ArgValue(args, L"--text");
            if (!hwnd || !SetWindowTextW(hwnd, text.c_str())) { code = 2; std::cerr << "set-child-text failed"; }
            else std::cout << "text-set";
        } else if (cmd == L"click-child") {
            auto hwnd = (HWND)(intptr_t)ArgLong(args, L"--hwnd");
            if (!hwnd || !PostMessageW(hwnd, BM_CLICK, 0, 0)) { code = 2; std::cerr << "click-child failed"; }
            else std::cout << "clicked";
        } else {
            std::cerr << "unknown command";
            code = 2;
        }
    } catch (const std::exception& ex) {
        std::cerr << ex.what();
        code = 10;
    }
    CoUninitialize();
    GdiplusShutdown(gdiToken);
    return code;
}
