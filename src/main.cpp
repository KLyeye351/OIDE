#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <filesystem>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "theme.hpp"
#include "runner.hpp"
#include "ai_client.hpp"
#include "debugger.hpp"

namespace fs = std::filesystem;

constexpr UINT WM_APP_RUN_DONE        = WM_APP + 101;
constexpr UINT WM_APP_STRESS_PROGRESS = WM_APP + 102;
constexpr UINT WM_APP_STRESS_DONE     = WM_APP + 103;
constexpr UINT WM_APP_AI_DONE         = WM_APP + 104;
constexpr UINT TIMER_HIGHLIGHT        = 1;
constexpr UINT TIMER_CONTEST          = 2;
constexpr UINT TIMER_ANIM             = 3;

constexpr int IDC_EDITOR       = 1001;
constexpr int IDC_INPUT        = 1002;
constexpr int IDC_EXPECTED     = 1003;
constexpr int IDC_ACTUAL       = 1004;
constexpr int IDC_LOG          = 1005;
constexpr int IDC_STRESS_STD   = 1006;
constexpr int IDC_STRESS_BRUTE = 1007;
constexpr int IDC_STRESS_GEN   = 1008;
constexpr int IDC_STRESS_LOG   = 1009;
constexpr int IDC_AI_OUTPUT    = 1010;
constexpr int IDC_AI_PROMPT    = 1011;
constexpr int IDC_DBG_WATCH    = 1012;
constexpr int IDC_DBG_VARS     = 1013;
constexpr int IDC_DBG_STACK    = 1014;

constexpr int IDM_FILE_OPEN      = 2001;
constexpr int IDM_FILE_RENAME    = 2002;
constexpr int IDM_FILE_DUPLICATE = 2003;
constexpr int IDM_FILE_EXPLORER  = 2004;
constexpr int IDM_FILE_DELETE    = 2005;
constexpr int IDM_WS_NEW         = 2006;
constexpr int IDM_WS_EXPLORER    = 2007;
constexpr int IDM_WS_REFRESH     = 2008;

enum ButtonId {
    BTN_NONE = 0,
    BTN_SIDEBAR,
    BTN_NEW,
    BTN_OPEN,
    BTN_SAVE,
    BTN_SNIPPET,
    BTN_PRESET,
    BTN_COMPILE,
    BTN_CONSOLE,
    BTN_DEBUG,
    BTN_RUN,
    BTN_THEME,
    BTN_ZEN,
    BTN_RIGHT,
    BTN_RTAB_CASES,
    BTN_RTAB_LOG,
    BTN_RTAB_DEBUG,
    BTN_RTAB_STRESS,
    BTN_RTAB_AI,
    BTN_STRESS_TOGGLE,
    BTN_AI_DEBUG,
    BTN_AI_GUIDE,
    BTN_AI_CONFIG,
    BTN_AI_SEND,
    BTN_SAMPLE_1,
    BTN_SAMPLE_2,
    BTN_SAMPLE_3,
    BTN_SAMPLE_CLEAR,
    BTN_DBG_START,
    BTN_DBG_NEXT,
    BTN_DBG_STEP,
    BTN_DBG_OUT,
    BTN_DBG_STOP,
    BTN_DBG_ADD_WATCH,
    BTN_DBG_CLR_WATCH,
};

struct UiButton {
    ButtonId id;
    RECT rc{};
    std::wstring text;
    bool accent = false;
    bool active = false;
};

struct AsyncJob {
    HWND hwnd;
    CompilerInfo compiler;
    fs::path srcPath;
    fs::path workspaceDir;
    int presetIdx;
    int mode; // 0 = F9 compile only, 1 = F11 compile+sample, 2 = F10 compile+console
    std::string input;
    std::string expected;
};

struct UndoSnapshot {
    std::wstring text;
    CHARRANGE sel{0, 0};
};

struct AppState {
    HWND hwnd = nullptr;
    HWND hEditor = nullptr;
    HWND hInput = nullptr;
    HWND hExpected = nullptr;
    HWND hActual = nullptr;
    HWND hLog = nullptr;
    HWND hStressStd = nullptr;
    HWND hStressBrute = nullptr;
    HWND hStressGen = nullptr;
    HWND hStressLog = nullptr;
    HWND hAiOutput = nullptr;
    HWND hAiPrompt = nullptr;
    HWND hDbgWatch = nullptr;
    HWND hDbgVars = nullptr;
    HWND hDbgStack = nullptr;
    WNDPROC origEditorProc = nullptr;

    int dpi = 96;
    const FluentTheme* theme = &THEME_LIGHT;
    HFONT hUiFont = nullptr;
    HFONT hUiBoldFont = nullptr;
    HFONT hCodeFont = nullptr;
    HFONT hSmallCodeFont = nullptr;
    HBRUSH hBrushSurface = nullptr;
    HBRUSH hBrushChrome = nullptr;
    HBRUSH hBrushPanel = nullptr;

    bool showLeft = true;
    bool showRight = true;
    bool zenMode = false;
    int rightTab = 0; // 0 = 样例, 1 = 日志, 2 = 调试, 3 = 对拍, 4 = AI
    bool busy = false;
    bool stressRunning = false;
    std::atomic<bool> stressCancel{false};
    bool aiBusy = false;
    AiConfig aiConfig;
    bool hasFreopen = false;
    bool dirty = false;
    bool highlighting = false;

    // 原生 GDB 调试器状态
    fs::path gdbPath;
    GdbSession gdb;
    std::set<int> breakpoints;
    std::vector<std::string> watchExprs;
    int debugCurrentLine = -1;
    int errorLine = -1;
    bool debugCrashed = false;
    std::wstring debugStatus = L"点击行号槽设断点，按 F5 自动以当前样例启动 GDB 调试";

    int presetIdx = 0;
    int fontPt = 115; // 11.5pt (unit: 0.1pt, 10pt=100)
    std::wstring codeFontName = L"Cascadia Mono";
    int cursorLine = 1;
    int cursorCol = 1;

    // 多组样例槽位 (0=#1, 1=#2, 2=#3)
    int sampleSlot = 0;

    // 考场/限时刷题计时器 (0=关闭, 1=正计时, 2=30分钟倒计时, 3=CSP-S 4小时倒计时)
    int timerMode = 0;
    int timerSeconds = 0;

    // 查找替换状态
    HWND hFindDlg = nullptr;
    std::wstring lastFindText;
    std::wstring lastReplaceText;

    fs::path exeDir;
    fs::path workspaceDir;
    fs::path currentFile;
    std::vector<fs::path> fileList;
    CompilerInfo compiler;

    std::wstring statusText = L"就绪 · 按 F11 编译并评测样例";
    std::wstring verdictStatus = L"IDLE";
    int lastCompileMs = 0;
    int lastRunMs = 0;

    std::vector<UiButton> buttons;
    ButtonId hoverBtn = BTN_NONE;
    int hoverFileIdx = -1;

    // 独立文本撤销 / 重做栈（不受语法高亮染色干扰）
    std::vector<UndoSnapshot> undoStack;
    std::vector<UndoSnapshot> redoStack;
    DWORD lastUndoTick = 0;

    // 60 FPS 原生 Fluent 动效状态（静止时自动停止计时器，0% CPU 占用）
    bool animActive = false;
    bool animPanelsInited = false;
    float animLeftW = 204.0f;
    float animRightW = 368.0f;
    float animFilePillY = -1.0f;
    float animRTabX = -1.0f;
    float animRTabW = 0.0f;
    float animSlotX = -1.0f;
    float animSlotW = 0.0f;
    float btnHoverT[48]{};
    float shimmerPhase = 0.0f;
    float verdictPulse = 0.0f;

    // Layout rects
    RECT rcTopBar{};
    RECT rcLeftBar{};
    RECT rcGutter{};
    RECT rcEditor{};
    RECT rcRightPanel{};
    RECT rcStatusBar{};
    RECT rcVerdict{};
    RECT rcRTabTrack{};
    RECT rcSlotTrack{};
};

static AppState g;
static void checkFreopenWarning();
static void layoutAll();
static std::wstring getWindowTextWStr(HWND h);
static void applyCppSyntaxHighlight();
static void updateCursorStatus();
static int S(int px);

static void startAnim() {
    if (!g.hwnd || g.animActive) return;
    g.animActive = true;
    SetTimer(g.hwnd, TIMER_ANIM, 16, nullptr);
}

static bool stepAnimations() {
    bool keepGoing = false;
    bool panelMoved = false;

    auto easeTo = [&](float& cur, float target, float speed, float eps = 0.45f) -> bool {
        float diff = target - cur;
        if (std::fabs(diff) <= eps) {
            if (cur != target) { cur = target; return true; }
            return false;
        }
        cur += diff * speed;
        keepGoing = true;
        return true;
    };

    float targetLeft = g.showLeft ? (float)S(204) : 0.0f;
    float targetRight = g.showRight ? (float)S(368) : 0.0f;
    if (!g.animPanelsInited) {
        g.animLeftW = targetLeft;
        g.animRightW = targetRight;
        g.animPanelsInited = true;
    } else {
        if (easeTo(g.animLeftW, targetLeft, 0.28f, 0.8f)) panelMoved = true;
        if (easeTo(g.animRightW, targetRight, 0.28f, 0.8f)) panelMoved = true;
    }

    for (int i = 0; i < 48; ++i) {
        float tgt = ((int)g.hoverBtn == i) ? 1.0f : 0.0f;
        easeTo(g.btnHoverT[i], tgt, 0.28f, 0.02f);
    }

    int activeFileIdx = -1;
    for (size_t i = 0; i < g.fileList.size(); ++i) {
        if (g.fileList[i] == g.currentFile) { activeFileIdx = (int)i; break; }
    }
    if (activeFileIdx >= 0) {
        float tgtY = (float)(g.rcLeftBar.top + S(40) + activeFileIdx * S(32));
        if (g.animFilePillY < 0.0f) g.animFilePillY = tgtY;
        else easeTo(g.animFilePillY, tgtY, 0.30f, 0.4f);
    }

    for (const auto& b : g.buttons) {
        if ((b.id == BTN_RTAB_CASES && g.rightTab == 0) ||
            (b.id == BTN_RTAB_LOG && g.rightTab == 1) ||
            (b.id == BTN_RTAB_DEBUG && g.rightTab == 2) ||
            (b.id == BTN_RTAB_STRESS && g.rightTab == 3) ||
            (b.id == BTN_RTAB_AI && g.rightTab == 4)) {
            float tx = (float)b.rc.left;
            float tw = (float)(b.rc.right - b.rc.left);
            if (g.animRTabX < 0.0f) { g.animRTabX = tx; g.animRTabW = tw; }
            else {
                easeTo(g.animRTabX, tx, 0.30f, 0.4f);
                easeTo(g.animRTabW, tw, 0.30f, 0.4f);
            }
        }
        if ((b.id == BTN_SAMPLE_1 && g.sampleSlot == 0) ||
            (b.id == BTN_SAMPLE_2 && g.sampleSlot == 1) ||
            (b.id == BTN_SAMPLE_3 && g.sampleSlot == 2)) {
            float tx = (float)b.rc.left;
            float tw = (float)(b.rc.right - b.rc.left);
            if (g.animSlotX < 0.0f) { g.animSlotX = tx; g.animSlotW = tw; }
            else {
                easeTo(g.animSlotX, tx, 0.30f, 0.4f);
                easeTo(g.animSlotW, tw, 0.30f, 0.4f);
            }
        }
    }

    if (g.busy || g.stressRunning || g.aiBusy) {
        g.shimmerPhase += 0.022f;
        if (g.shimmerPhase > 1.35f) g.shimmerPhase = -0.35f;
        keepGoing = true;
    }

    if (g.verdictPulse > 0.01f) {
        g.verdictPulse *= 0.88f;
        if (g.verdictPulse < 0.01f) g.verdictPulse = 0.0f;
        else keepGoing = true;
    }

    if (panelMoved) {
        layoutAll();
    } else {
        InvalidateRect(g.hwnd, nullptr, FALSE);
    }

    if (!keepGoing) {
        KillTimer(g.hwnd, TIMER_ANIM);
        g.animActive = false;
    }
    return keepGoing;
}

static UndoSnapshot captureEditorSnapshot() {
    UndoSnapshot s;
    s.text = getWindowTextWStr(g.hEditor);
    SendMessageW(g.hEditor, EM_EXGETSEL, 0, (LPARAM)&s.sel);
    return s;
}

static void resetUndoHistory() {
    g.undoStack.clear();
    g.redoStack.clear();
    g.undoStack.push_back(captureEditorSnapshot());
    g.lastUndoTick = GetTickCount();
}

static void recordUndoSnapshot(bool /*forceNew*/) {
    if (!g.hEditor || g.highlighting) return;
    UndoSnapshot cur = captureEditorSnapshot();
    if (!g.undoStack.empty() && g.undoStack.back().text == cur.text) return;

    g.redoStack.clear();
    g.undoStack.push_back(std::move(cur));
    if (g.undoStack.size() > 1000) {
        g.undoStack.erase(g.undoStack.begin());
    }
}

static void applySnapshot(const UndoSnapshot& snap) {
    KillTimer(g.hwnd, TIMER_HIGHLIGHT);
    g.highlighting = true;
    SendMessageW(g.hEditor, WM_SETREDRAW, FALSE, 0);
    SetWindowTextW(g.hEditor, snap.text.c_str());
    {
        PARAFORMAT2 pf{};
        pf.cbSize = sizeof(pf);
        pf.dwMask = PFM_LINESPACING;
        pf.bLineSpacingRule = 5;
        pf.dyLineSpacing = 27;
        CHARRANGE all{0, -1};
        SendMessageW(g.hEditor, EM_EXSETSEL, 0, (LPARAM)&all);
        SendMessageW(g.hEditor, EM_SETPARAFORMAT, 0, (LPARAM)&pf);
    }
    SendMessageW(g.hEditor, EM_EXSETSEL, 0, (LPARAM)&snap.sel);
    SendMessageW(g.hEditor, WM_SETREDRAW, TRUE, 0);
    g.highlighting = false;

    g.dirty = true;
    applyCppSyntaxHighlight();
    checkFreopenWarning();
    updateCursorStatus();
    InvalidateRect(g.hwnd, &g.rcTopBar, FALSE);
}

static void performUndo() {
    if (!g.hEditor || g.undoStack.size() <= 1) return;
    g.redoStack.push_back(std::move(g.undoStack.back()));
    g.undoStack.pop_back();
    applySnapshot(g.undoStack.back());
}

static void performRedo() {
    if (!g.hEditor || g.redoStack.empty()) return;
    UndoSnapshot next = std::move(g.redoStack.back());
    g.redoStack.pop_back();
    g.undoStack.push_back(next);
    applySnapshot(next);
}

static int S(int px) {
    return MulDiv(px, g.dpi, 96);
}

static const char* OI_TEMPLATE =
    "#include <bits/stdc++.h>\n"
    "using namespace std;\n\n"
    "int main() {\n"
    "    ios::sync_with_stdio(false);\n"
    "    cin.tie(nullptr);\n\n"
    "    return 0;\n"
    "}\n";

static const std::set<std::wstring> CPP_KEYWORDS = {
    L"using", L"namespace", L"return", L"if", L"else", L"for", L"while", L"do",
    L"break", L"continue", L"switch", L"case", L"default", L"struct", L"class",
    L"public", L"private", L"const", L"constexpr", L"auto", L"static", L"inline",
    L"template", L"typename", L"sizeof", L"true", L"false", L"nullptr", L"new", L"delete"
};

static const std::set<std::wstring> CPP_TYPES = {
    L"int", L"long", L"short", L"void", L"bool", L"char", L"double", L"float",
    L"unsigned", L"signed", L"size_t", L"ll", L"string", L"vector", L"pair",
    L"map", L"set", L"unordered_map", L"unordered_set", L"queue", L"stack",
    L"priority_queue", L"deque", L"greater", L"bitset", L"array"
};

static const std::set<std::wstring> CPP_FUNCS = {
    L"main", L"cin", L"cout", L"ios", L"sync_with_stdio", L"tie", L"sort",
    L"min", L"max", L"swap", L"fill", L"memset", L"memcpy", L"freopen",
    L"scanf", L"printf", L"getline", L"push_back", L"emplace_back", L"push",
    L"pop", L"top", L"front", L"back", L"empty", L"size", L"begin", L"end",
    L"lower_bound", L"upper_bound", L"gcd", L"abs", L"sqrt"
};

static std::wstring getWindowTextWStr(HWND h) {
    int len = GetWindowTextLengthW(h);
    if (len <= 0) return L"";
    std::wstring buf(len + 1, L'\0');
    GetWindowTextW(h, &buf[0], len + 1);
    buf.resize(len);
    return buf;
}

static std::string getRichEditUtf8(HWND h) {
    std::wstring w = getWindowTextWStr(h);
    std::wstring norm;
    norm.reserve(w.size());
    for (size_t i = 0; i < w.size(); ++i) {
        if (w[i] == L'\r' && i + 1 < w.size() && w[i + 1] == L'\n') continue;
        if (w[i] == L'\r') norm.push_back(L'\n');
        else norm.push_back(w[i]);
    }
    return wideToUtf8(norm);
}

static void updateCursorStatus() {
    if (!g.hEditor) return;
    CHARRANGE cr{};
    SendMessageW(g.hEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
    int lineIdx = (int)SendMessageW(g.hEditor, EM_EXLINEFROMCHAR, 0, cr.cpMin);
    int lineStart = (int)SendMessageW(g.hEditor, EM_LINEINDEX, lineIdx, 0);
    g.cursorLine = lineIdx + 1;
    g.cursorCol = (cr.cpMin - lineStart) + 1;
    InvalidateRect(g.hwnd, &g.rcStatusBar, FALSE);
    InvalidateRect(g.hwnd, &g.rcGutter, FALSE);
}

// ===================== 轻量无闪烁 C++ 语法高亮 =====================
static void applyCppSyntaxHighlight() {
    if (!g.hEditor || g.highlighting) return;
    g.highlighting = true;

    std::wstring text = getWindowTextWStr(g.hEditor);
    // RichEdit 内部偏移以 \r 为单字符换行，归一化一下便于索引完全对齐
    std::wstring clean;
    clean.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == L'\r' && i + 1 < text.size() && text[i + 1] == L'\n') continue;
        clean.push_back(text[i]);
    }

    DWORD oldMask = (DWORD)SendMessageW(g.hEditor, EM_GETEVENTMASK, 0, 0);
    SendMessageW(g.hEditor, EM_SETEVENTMASK, 0, 0);
    SendMessageW(g.hEditor, WM_SETREDRAW, FALSE, 0);

    CHARRANGE oldSel{};
    SendMessageW(g.hEditor, EM_EXGETSEL, 0, (LPARAM)&oldSel);
    POINT oldScroll{};
    SendMessageW(g.hEditor, EM_GETSCROLLPOS, 0, (LPARAM)&oldScroll);

    auto colorRange = [&](LONG start, LONG end, COLORREF col, bool bold = false) {
        CHARRANGE cr{start, end};
        SendMessageW(g.hEditor, EM_EXSETSEL, 0, (LPARAM)&cr);
        CHARFORMAT2W cf{};
        cf.cbSize = sizeof(cf);
        cf.dwMask = CFM_COLOR | CFM_BOLD;
        cf.crTextColor = col;
        cf.dwEffects = bold ? CFE_BOLD : 0;
        SendMessageW(g.hEditor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    };

    // 重置全文为基础前景色
    colorRange(0, (LONG)clean.size(), g.theme->text, false);

    size_t n = clean.size();
    size_t i = 0;
    while (i < n) {
        wchar_t c = clean[i];

        // 单行注释
        if (c == L'/' && i + 1 < n && clean[i + 1] == L'/') {
            size_t s = i;
            while (i < n && clean[i] != L'\n' && clean[i] != L'\r') ++i;
            colorRange((LONG)s, (LONG)i, g.theme->synCom);
            continue;
        }
        // 多行注释
        if (c == L'/' && i + 1 < n && clean[i + 1] == L'*') {
            size_t s = i;
            i += 2;
            while (i + 1 < n && !(clean[i] == L'*' && clean[i + 1] == L'/')) ++i;
            if (i + 1 < n) i += 2; else i = n;
            colorRange((LONG)s, (LONG)i, g.theme->synCom);
            continue;
        }
        // 预处理指令
        if (c == L'#') {
            size_t s = i;
            while (i < n && clean[i] != L'\n' && clean[i] != L'\r') ++i;
            colorRange((LONG)s, (LONG)i, g.theme->synPre);
            continue;
        }
        // 字符串 / 字符常量
        if (c == L'"' || c == L'\'') {
            wchar_t q = c;
            size_t s = i++;
            while (i < n && clean[i] != L'\n' && clean[i] != L'\r') {
                if (clean[i] == L'\\' && i + 1 < n) { i += 2; continue; }
                if (clean[i] == q) { ++i; break; }
                ++i;
            }
            colorRange((LONG)s, (LONG)i, g.theme->synStr);
            continue;
        }
        // 数字
        if (iswdigit(c)) {
            size_t s = i++;
            while (i < n && (iswalnum(clean[i]) || clean[i] == L'.' || clean[i] == L'_')) ++i;
            colorRange((LONG)s, (LONG)i, g.theme->synNum);
            continue;
        }
        // 标识符
        if (iswalpha(c) || c == L'_') {
            size_t s = i++;
            while (i < n && (iswalnum(clean[i]) || clean[i] == L'_')) ++i;
            std::wstring word = clean.substr(s, i - s);
            if (CPP_KEYWORDS.count(word)) {
                colorRange((LONG)s, (LONG)i, g.theme->synKw, true);
            } else if (CPP_TYPES.count(word)) {
                colorRange((LONG)s, (LONG)i, g.theme->synType);
            } else if (CPP_FUNCS.count(word)) {
                colorRange((LONG)s, (LONG)i, g.theme->synFn);
            }
            continue;
        }
        ++i;
    }

    SendMessageW(g.hEditor, EM_EXSETSEL, 0, (LPARAM)&oldSel);
    SendMessageW(g.hEditor, EM_SETSCROLLPOS, 0, (LPARAM)&oldScroll);
    SendMessageW(g.hEditor, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g.hEditor, nullptr, FALSE);
    InvalidateRect(g.hwnd, &g.rcGutter, FALSE);
    SendMessageW(g.hEditor, EM_SETEVENTMASK, 0, oldMask);
    g.highlighting = false;
}

static bool isFontInstalled(const wchar_t* faceName) {
    HDC hdc = GetDC(nullptr);
    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    wcsncpy(lf.lfFaceName, faceName, LF_FACESIZE - 1);
    bool found = false;
    auto cb = [](const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM lp) -> int {
        *(bool*)lp = true;
        return 0;
    };
    EnumFontFamiliesExW(hdc, &lf, (FONTENUMPROCW)cb, (LPARAM)&found, 0);
    ReleaseDC(nullptr, hdc);
    return found;
}

static std::wstring pickBestCodeFont() {
    const wchar_t* preferred[] = {
        L"JetBrains Mono",
        L"Cascadia Mono",
        L"Cascadia Code",
        L"Fira Code",
        L"Consolas",
    };
    for (const wchar_t* f : preferred) {
        if (isFontInstalled(f)) return f;
    }
    return L"Consolas";
}

// ===================== 字体与主题刷子管理 =====================
static void recreateResources() {
    if (g.hUiFont) DeleteObject(g.hUiFont);
    if (g.hUiBoldFont) DeleteObject(g.hUiBoldFont);
    if (g.hCodeFont) DeleteObject(g.hCodeFont);
    if (g.hSmallCodeFont) DeleteObject(g.hSmallCodeFont);
    if (g.hBrushSurface) DeleteObject(g.hBrushSurface);
    if (g.hBrushChrome) DeleteObject(g.hBrushChrome);
    if (g.hBrushPanel) DeleteObject(g.hBrushPanel);

    g.codeFontName = pickBestCodeFont();
    int codePx = MulDiv(g.fontPt, g.dpi, 720); // 0.1pt -> px

    g.hUiFont = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    g.hUiBoldFont = CreateFontW(-S(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    g.hCodeFont = CreateFontW(-codePx, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH, g.codeFontName.c_str());
    g.hSmallCodeFont = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                   OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH, g.codeFontName.c_str());

    g.hBrushSurface = CreateSolidBrush(g.theme->surface);
    g.hBrushChrome = CreateSolidBrush(g.theme->chrome);
    g.hBrushPanel = CreateSolidBrush(g.theme->panel);

    if (g.hEditor) {
        SendMessageW(g.hEditor, EM_SETBKGNDCOLOR, 0, g.theme->bg);
        SendMessageW(g.hEditor, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(S(12), S(12)));

        CHARFORMAT2W cf{};
        cf.cbSize = sizeof(cf);
        cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR;
        wcsncpy(cf.szFaceName, g.codeFontName.c_str(), LF_FACESIZE - 1);
        cf.yHeight = g.fontPt * 2; // 0.1pt * 2 = twips (1pt = 20 twips)
        cf.crTextColor = g.theme->text;
        SendMessageW(g.hEditor, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
        SendMessageW(g.hEditor, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);

        // 舒适 1.35 倍行距
        PARAFORMAT2 pf{};
        pf.cbSize = sizeof(pf);
        pf.dwMask = PFM_LINESPACING;
        pf.bLineSpacingRule = 5; // dyLineSpacing / 20 lines
        pf.dyLineSpacing = 27;   // 27 / 20 = 1.35x
        SendMessageW(g.hEditor, EM_SETPARAFORMAT, 0, (LPARAM)&pf);
    }

    HWND edits[] = { g.hInput, g.hExpected, g.hActual, g.hLog, g.hStressStd, g.hStressBrute, g.hStressGen, g.hStressLog, g.hDbgWatch, g.hDbgVars, g.hDbgStack };
    for (HWND h : edits) {
        if (h) SendMessageW(h, WM_SETFONT, (WPARAM)g.hSmallCodeFont, TRUE);
    }
    if (g.hAiOutput) SendMessageW(g.hAiOutput, WM_SETFONT, (WPARAM)g.hUiFont, TRUE);
    if (g.hAiPrompt) SendMessageW(g.hAiPrompt, WM_SETFONT, (WPARAM)g.hUiFont, TRUE);

    applyDwmTheme(g.hwnd, g.theme->isDark);
}

static void adjustFontSize(int deltaTenthPt) {
    int next = deltaTenthPt == 0 ? 115 : std::max(85, std::min(220, g.fontPt + deltaTenthPt));
    if (next == g.fontPt) return;
    g.fontPt = next;
    recreateResources();
    applyCppSyntaxHighlight();
    InvalidateRect(g.hwnd, nullptr, FALSE);
}

// ===================== 文件与样例持久化 =====================
static void refreshFileList() {
    g.fileList.clear();
    std::error_code ec;
    fs::create_directories(g.workspaceDir, ec);
    static const std::set<std::wstring> exts = { L".cpp", L".cc", L".cxx", L".c", L".h", L".hpp" };
    for (const auto& entry : fs::directory_iterator(g.workspaceDir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        std::wstring ext = entry.path().extension().wstring();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
        if (exts.count(ext)) g.fileList.push_back(entry.path());
    }
    std::sort(g.fileList.begin(), g.fileList.end(), [](const fs::path& a, const fs::path& b) {
        return a.filename().wstring() < b.filename().wstring();
    });
}

static fs::path sampleInPath(const fs::path& file, int slot) {
    fs::path dir = g.workspaceDir / L".oide-cases";
    if (slot == 0) return dir / (file.filename().wstring() + L".in");
    return dir / (file.filename().wstring() + L"." + std::to_wstring(slot + 1) + L".in");
}

static fs::path sampleAnsPath(const fs::path& file, int slot) {
    fs::path dir = g.workspaceDir / L".oide-cases";
    if (slot == 0) return dir / (file.filename().wstring() + L".ans");
    return dir / (file.filename().wstring() + L"." + std::to_wstring(slot + 1) + L".ans");
}

static void saveCurrentSample() {
    if (g.currentFile.empty()) return;
    std::string inp = wideToUtf8(getWindowTextWStr(g.hInput));
    std::string exp = wideToUtf8(getWindowTextWStr(g.hExpected));
    writeFileUtf8(sampleInPath(g.currentFile, g.sampleSlot), inp);
    writeFileUtf8(sampleAnsPath(g.currentFile, g.sampleSlot), exp);
}

static void loadSampleForFile(const fs::path& file) {
    std::string inp = readFileUtf8(sampleInPath(file, g.sampleSlot));
    std::string exp = readFileUtf8(sampleAnsPath(file, g.sampleSlot));
    SetWindowTextW(g.hInput, utf8ToWide(inp).c_str());
    SetWindowTextW(g.hExpected, utf8ToWide(exp).c_str());
    SetWindowTextW(g.hActual, L"");
    g.verdictStatus = L"IDLE";
}

static void switchSampleSlot(int nextSlot) {
    if (nextSlot < 0 || nextSlot > 2 || nextSlot == g.sampleSlot) return;
    saveCurrentSample();
    g.sampleSlot = nextSlot;
    if (!g.currentFile.empty()) loadSampleForFile(g.currentFile);
    layoutAll();
}

static void clearCurrentSample() {
    SetWindowTextW(g.hInput, L"");
    SetWindowTextW(g.hExpected, L"");
    SetWindowTextW(g.hActual, L"");
    g.verdictStatus = L"IDLE";
    saveCurrentSample();
    InvalidateRect(g.hwnd, &g.rcRightPanel, FALSE);
}

// ===================== 考场/限时做题计时器 =====================
static std::wstring formatTimerClock(int sec) {
    if (sec < 0) sec = 0;
    int h = sec / 3600;
    int m = (sec % 3600) / 60;
    int s = sec % 60;
    wchar_t buf[32];
    std::swprintf(buf, 32, L"%02d:%02d:%02d", h, m, s);
    return buf;
}

static void cycleContestTimer() {
    g.timerMode = (g.timerMode + 1) % 4;
    if (g.timerMode == 0) {
        KillTimer(g.hwnd, TIMER_CONTEST);
        g.timerSeconds = 0;
        g.statusText = L"计时器已关闭";
    } else if (g.timerMode == 1) {
        g.timerSeconds = 0;
        SetTimer(g.hwnd, TIMER_CONTEST, 1000, nullptr);
        g.statusText = L"已开启正计时 (Ctrl+Shift+T 切换模式)";
    } else if (g.timerMode == 2) {
        g.timerSeconds = 30 * 60;
        SetTimer(g.hwnd, TIMER_CONTEST, 1000, nullptr);
        g.statusText = L"已开启 30 分钟单题限时倒计时";
    } else {
        g.timerSeconds = 4 * 3600;
        SetTimer(g.hwnd, TIMER_CONTEST, 1000, nullptr);
        g.statusText = L"已开启 CSP-S 4 小时模拟考倒计时";
    }
    InvalidateRect(g.hwnd, &g.rcStatusBar, FALSE);
    InvalidateRect(g.hwnd, &g.rcRightPanel, FALSE);
}

// ===================== C++ 智能自动缩进排版 (Ctrl+Shift+F) =====================
static void formatCppCode() {
    if (!g.hEditor) return;
    std::string raw = getRichEditUtf8(g.hEditor);
    if (raw.empty()) return;

    std::istringstream iss(raw);
    std::string line;
    std::ostringstream out;
    int indent = 0;
    bool inBlockComment = false;
    bool first = true;

    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        // 去掉行首尾空白
        size_t s = line.find_first_not_of(" \t");
        if (s == std::string::npos) {
            if (!first) out << "\r\n";
            first = false;
            continue;
        }
        size_t e = line.find_last_not_of(" \t");
        std::string trimmed = line.substr(s, e - s + 1);

        bool isPreproc = (!inBlockComment && trimmed[0] == '#');
        int leadingClose = 0;
        if (!inBlockComment && !isPreproc) {
            for (char ch : trimmed) {
                if (ch == '}') leadingClose++;
                else break;
            }
        }
        bool isLabel = (!inBlockComment && (
            trimmed.rfind("case ", 0) == 0 ||
            trimmed.rfind("default:", 0) == 0 ||
            trimmed == "public:" || trimmed == "private:" || trimmed == "protected:"
        ));

        int lineIndent = isPreproc ? 0 : std::max(0, indent - leadingClose - (isLabel ? 1 : 0));
        if (!first) out << "\r\n";
        first = false;
        for (int k = 0; k < lineIndent; ++k) out << "    ";
        out << trimmed;

        // 统计本行有效花括号变化（忽略注释与字符串）
        int netBrace = 0;
        bool inStr = false, inChr = false;
        for (size_t i = 0; i < trimmed.size(); ++i) {
            char c = trimmed[i];
            if (inBlockComment) {
                if (c == '*' && i + 1 < trimmed.size() && trimmed[i + 1] == '/') { inBlockComment = false; ++i; }
                continue;
            }
            if (inStr) {
                if (c == '\\' && i + 1 < trimmed.size()) { ++i; continue; }
                if (c == '"') inStr = false;
                continue;
            }
            if (inChr) {
                if (c == '\\' && i + 1 < trimmed.size()) { ++i; continue; }
                if (c == '\'') inChr = false;
                continue;
            }
            if (c == '/' && i + 1 < trimmed.size() && trimmed[i + 1] == '/') break;
            if (c == '/' && i + 1 < trimmed.size() && trimmed[i + 1] == '*') { inBlockComment = true; ++i; continue; }
            if (c == '"') { inStr = true; continue; }
            if (c == '\'') { inChr = true; continue; }
            if (c == '{') netBrace++;
            else if (c == '}') netBrace--;
        }
        if (!isPreproc) indent = std::max(0, indent + netBrace);
    }

    std::wstring formatted = utf8ToWide(out.str());
    g.highlighting = true;
    SetWindowTextW(g.hEditor, formatted.c_str());
    {
        PARAFORMAT2 pf{};
        pf.cbSize = sizeof(pf);
        pf.dwMask = PFM_LINESPACING;
        pf.bLineSpacingRule = 5;
        pf.dyLineSpacing = 27;
        CHARRANGE all{0, -1};
        SendMessageW(g.hEditor, EM_EXSETSEL, 0, (LPARAM)&all);
        SendMessageW(g.hEditor, EM_SETPARAFORMAT, 0, (LPARAM)&pf);
        CHARRANGE home{0, 0};
        SendMessageW(g.hEditor, EM_EXSETSEL, 0, (LPARAM)&home);
    }
    g.highlighting = false;
    g.dirty = true;
    recordUndoSnapshot(true);
    applyCppSyntaxHighlight();
    updateCursorStatus();
    g.statusText = L"已完成 C++ 代码自动缩进排版 (Ctrl+Z 可撤销)";
    InvalidateRect(g.hwnd, nullptr, FALSE);
}

// ===================== 原生查找与替换 (Ctrl+F / Ctrl+H / F3) =====================
static bool findNextInEditor(const std::wstring& query) {
    if (!g.hEditor || query.empty()) return false;
    g.lastFindText = query;
    CHARRANGE cr{};
    SendMessageW(g.hEditor, EM_EXGETSEL, 0, (LPARAM)&cr);

    FINDTEXTEXW ft{};
    ft.chrg.cpMin = cr.cpMax;
    ft.chrg.cpMax = -1;
    ft.lpstrText = query.c_str();
    LRESULT pos = SendMessageW(g.hEditor, EM_FINDTEXTEXW, FR_DOWN, (LPARAM)&ft);
    if (pos == -1) {
        // 回到顶部循环查找
        ft.chrg.cpMin = 0;
        ft.chrg.cpMax = cr.cpMax;
        pos = SendMessageW(g.hEditor, EM_FINDTEXTEXW, FR_DOWN, (LPARAM)&ft);
    }
    if (pos != -1) {
        SendMessageW(g.hEditor, EM_EXSETSEL, 0, (LPARAM)&ft.chrgText);
        SendMessageW(g.hEditor, EM_SCROLLCARET, 0, 0);
        updateCursorStatus();
        return true;
    }
    g.statusText = L"未找到 \"" + query + L"\"";
    InvalidateRect(g.hwnd, &g.rcRightPanel, FALSE);
    return false;
}

static void replaceAllInEditor(const std::wstring& findStr, const std::wstring& repStr) {
    if (!g.hEditor || findStr.empty()) return;
    g.lastFindText = findStr;
    g.lastReplaceText = repStr;
    std::wstring text = getWindowTextWStr(g.hEditor);
    std::wstring out;
    out.reserve(text.size());
    size_t pos = 0;
    int count = 0;
    while (true) {
        size_t hit = text.find(findStr, pos);
        if (hit == std::wstring::npos) {
            out.append(text, pos, std::wstring::npos);
            break;
        }
        out.append(text, pos, hit - pos);
        out.append(repStr);
        pos = hit + findStr.size();
        count++;
    }
    if (count == 0) {
        g.statusText = L"未找到可替换的内容";
        InvalidateRect(g.hwnd, &g.rcRightPanel, FALSE);
        return;
    }
    g.highlighting = true;
    SetWindowTextW(g.hEditor, out.c_str());
    {
        PARAFORMAT2 pf{};
        pf.cbSize = sizeof(pf);
        pf.dwMask = PFM_LINESPACING;
        pf.bLineSpacingRule = 5;
        pf.dyLineSpacing = 27;
        CHARRANGE all{0, -1};
        SendMessageW(g.hEditor, EM_EXSETSEL, 0, (LPARAM)&all);
        SendMessageW(g.hEditor, EM_SETPARAFORMAT, 0, (LPARAM)&pf);
        CHARRANGE home{0, 0};
        SendMessageW(g.hEditor, EM_EXSETSEL, 0, (LPARAM)&home);
    }
    g.highlighting = false;
    g.dirty = true;
    recordUndoSnapshot(true);
    applyCppSyntaxHighlight();
    g.statusText = L"已全部替换 " + std::to_wstring(count) + L" 处 (Ctrl+Z 可撤销)";
    InvalidateRect(g.hwnd, nullptr, FALSE);
}

static LRESULT CALLBACK FindDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            applyDwmTheme(hwnd, g.theme->isDark);
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            auto mkLbl = [&](const wchar_t* txt, int y) {
                HWND h = CreateWindowExW(0, L"STATIC", txt, WS_CHILD | WS_VISIBLE, S(14), y, S(64), S(24), hwnd, nullptr, hInst, nullptr);
                SendMessageW(h, WM_SETFONT, (WPARAM)g.hUiFont, TRUE);
            };
            mkLbl(L"查找：", S(16));
            mkLbl(L"替换为：", S(50));

            HWND hFind = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", g.lastFindText.c_str(),
                                         WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, S(80), S(14), S(268), S(26), hwnd, (HMENU)301, hInst, nullptr);
            HWND hRep = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", g.lastReplaceText.c_str(),
                                        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, S(80), S(48), S(268), S(26), hwnd, (HMENU)302, hInst, nullptr);
            SendMessageW(hFind, WM_SETFONT, (WPARAM)g.hSmallCodeFont, TRUE);
            SendMessageW(hRep, WM_SETFONT, (WPARAM)g.hSmallCodeFont, TRUE);

            auto mkBtn = [&](const wchar_t* txt, int x, int w, int id, bool def = false) {
                HWND h = CreateWindowExW(0, L"BUTTON", txt, WS_CHILD | WS_VISIBLE | (def ? BS_DEFPUSHBUTTON : 0),
                                         x, S(88), w, S(28), hwnd, (HMENU)(INT_PTR)id, hInst, nullptr);
                SendMessageW(h, WM_SETFONT, (WPARAM)g.hUiFont, TRUE);
            };
            mkBtn(L"查找下一个", S(80), S(88), 311, true);
            mkBtn(L"替换", S(174), S(62), 312);
            mkBtn(L"全部替换", S(242), S(78), 313);
            SetFocus(hFind);
            SendMessageW(hFind, EM_SETSEL, 0, -1);
            return 0;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORDLG: {
            HDC hdc = (HDC)wParam;
            SetTextColor(hdc, g.theme->text);
            SetBkColor(hdc, g.theme->panel);
            return (LRESULT)g.hBrushPanel;
        }
        case WM_CTLCOLOREDIT: {
            HDC hdc = (HDC)wParam;
            SetTextColor(hdc, g.theme->text);
            SetBkColor(hdc, g.theme->surface);
            return (LRESULT)g.hBrushSurface;
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            std::wstring f = getWindowTextWStr(GetDlgItem(hwnd, 301));
            std::wstring r = getWindowTextWStr(GetDlgItem(hwnd, 302));
            if (id == 311) {
                findNextInEditor(f);
                return 0;
            }
            if (id == 312) {
                CHARRANGE cr{};
                SendMessageW(g.hEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
                if (cr.cpMax > cr.cpMin) {
                    SendMessageW(g.hEditor, EM_REPLACESEL, TRUE, (LPARAM)r.c_str());
                    recordUndoSnapshot(true);
                    applyCppSyntaxHighlight();
                }
                findNextInEditor(f);
                return 0;
            }
            if (id == 313) {
                replaceAllInEditor(f, r);
                return 0;
            }
            break;
        }
        case WM_CLOSE:
            DestroyWindow(hwnd);
            g.hFindDlg = nullptr;
            SetFocus(g.hEditor);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void showFindReplaceDialog(bool focusReplace) {
    // 如果编辑器当前选中了短文本，自动带入查找框
    CHARRANGE cr{};
    SendMessageW(g.hEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
    if (cr.cpMax > cr.cpMin && (cr.cpMax - cr.cpMin) <= 64) {
        std::wstring sel(cr.cpMax - cr.cpMin + 1, L'\0');
        SendMessageW(g.hEditor, EM_GETSELTEXT, 0, (LPARAM)&sel[0]);
        sel.resize(wcslen(sel.c_str()));
        if (sel.find(L'\r') == std::wstring::npos && sel.find(L'\n') == std::wstring::npos) {
            g.lastFindText = sel;
        }
    }

    if (g.hFindDlg && IsWindow(g.hFindDlg)) {
        SetWindowTextW(GetDlgItem(g.hFindDlg, 301), g.lastFindText.c_str());
        ShowWindow(g.hFindDlg, SW_SHOW);
        SetForegroundWindow(g.hFindDlg);
        HWND target = GetDlgItem(g.hFindDlg, focusReplace ? 302 : 301);
        SetFocus(target);
        SendMessageW(target, EM_SETSEL, 0, -1);
        return;
    }

    static bool reg = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!reg) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = FindDlgProc;
        wc.hInstance = hInst;
        wc.lpszClassName = L"OIDE_FindReplaceDlg";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = g.hBrushPanel;
        RegisterClassExW(&wc);
        reg = true;
    }
    RECT pr{};
    GetWindowRect(g.hwnd, &pr);
    int w = S(374), h = S(162);
    g.hFindDlg = CreateWindowExW(WS_EX_TOOLWINDOW, L"OIDE_FindReplaceDlg", L"查找与替换 (Ctrl+F / Ctrl+H)",
                                 WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                                 pr.right - w - S(40), pr.top + S(70), w, h, g.hwnd, nullptr, hInst, nullptr);
    if (focusReplace) SetFocus(GetDlgItem(g.hFindDlg, 302));
}

static void saveCurrentFile() {
    if (g.currentFile.empty()) return;
    writeFileUtf8(g.currentFile, getRichEditUtf8(g.hEditor));
    saveCurrentSample();
    g.dirty = false;
    g.statusText = L"已保存 " + g.currentFile.filename().wstring();
    InvalidateRect(g.hwnd, &g.rcTopBar, FALSE);
    InvalidateRect(g.hwnd, &g.rcStatusBar, FALSE);
}

static void openFile(const fs::path& path) {
    if (g.gdb.isRunning()) g.gdb.stop();
    g.breakpoints.clear();
    g.debugCurrentLine = -1;
    g.errorLine = -1;
    g.debugCrashed = false;
    if (!g.currentFile.empty() && g.dirty) {
        saveCurrentFile();
    }
    KillTimer(g.hwnd, TIMER_HIGHLIGHT);
    g.currentFile = path;
    std::string content = readFileUtf8(path);
    g.highlighting = true;
    SetWindowTextW(g.hEditor, utf8ToWide(content).c_str());
    SendMessageW(g.hEditor, EM_EMPTYUNDOBUFFER, 0, 0);
    {
        CHARFORMAT2W cf{};
        cf.cbSize = sizeof(cf);
        cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR | CFM_BOLD;
        wcsncpy(cf.szFaceName, g.codeFontName.c_str(), LF_FACESIZE - 1);
        cf.yHeight = g.fontPt * 2;
        cf.crTextColor = g.theme->text;
        cf.dwEffects = 0;
        SendMessageW(g.hEditor, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);

        PARAFORMAT2 pf{};
        pf.cbSize = sizeof(pf);
        pf.dwMask = PFM_LINESPACING;
        pf.bLineSpacingRule = 5;
        pf.dyLineSpacing = 27;
        CHARRANGE all{0, -1};
        SendMessageW(g.hEditor, EM_EXSETSEL, 0, (LPARAM)&all);
        SendMessageW(g.hEditor, EM_SETPARAFORMAT, 0, (LPARAM)&pf);
        CHARRANGE home{0, 0};
        SendMessageW(g.hEditor, EM_EXSETSEL, 0, (LPARAM)&home);
    }
    g.highlighting = false;
    g.dirty = false;
    SetWindowTextW(g.hLog, L"");
    loadSampleForFile(path);
    if (!content.empty()) applyCppSyntaxHighlight();
    resetUndoHistory();
    checkFreopenWarning();
    if (g.hStressStd) SetWindowTextW(g.hStressStd, path.filename().wstring().c_str());
    updateCursorStatus();
    SetWindowTextW(g.hwnd, (L"OIDE — " + path.filename().wstring()).c_str());
    g.statusText = L"已打开 " + path.filename().wstring() + L" · 按 F11 编译评测";
    InvalidateRect(g.hwnd, nullptr, FALSE);
    SetFocus(g.hEditor);
}

static void createNewCppFile() {
    for (int i = 1; i <= 999; ++i) {
        fs::path cand = g.workspaceDir / (L"Problem" + std::to_wstring(i) + L".cpp");
        std::error_code ec;
        if (!fs::exists(cand, ec)) {
            writeFileUtf8(cand, "");
            refreshFileList();
            openFile(cand);
            return;
        }
    }
}

static void clearEditorWhenEmpty() {
    KillTimer(g.hwnd, TIMER_HIGHLIGHT);
    g.currentFile.clear();
    g.highlighting = true;
    SetWindowTextW(g.hEditor, L"");
    SendMessageW(g.hEditor, EM_EMPTYUNDOBUFFER, 0, 0);
    g.highlighting = false;
    g.dirty = false;
    resetUndoHistory();
    SetWindowTextW(g.hInput, L"");
    SetWindowTextW(g.hExpected, L"");
    SetWindowTextW(g.hActual, L"");
    SetWindowTextW(g.hLog, L"");
    g.verdictStatus = L"IDLE";
    SetWindowTextW(g.hwnd, L"OIDE — 现代轻量 OI C++ IDE");
    g.statusText = L"工作区为空 · 点击 + 新建 或按 Ctrl+N 创建文件";
    InvalidateRect(g.hwnd, nullptr, FALSE);
}

// ===================== 极简原生重命名弹窗 =====================
struct RenameDlgState {
    HWND hEdit = nullptr;
    std::wstring result;
    bool accepted = false;
    bool done = false;
};

static LRESULT CALLBACK RenameDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* st = (RenameDlgState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            auto* cs = (CREATESTRUCTW*)lParam;
            st = (RenameDlgState*)cs->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            applyDwmTheme(hwnd, g.theme->isDark);

            HWND hLabel = CreateWindowExW(0, L"STATIC", L"输入新的文件名：", WS_CHILD | WS_VISIBLE,
                                          S(16), S(14), S(320), S(20), hwnd, nullptr, cs->hInstance, nullptr);
            SendMessageW(hLabel, WM_SETFONT, (WPARAM)g.hUiFont, TRUE);

            st->hEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", st->result.c_str(),
                                        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                        S(16), S(40), S(328), S(28), hwnd, (HMENU)101, cs->hInstance, nullptr);
            SendMessageW(st->hEdit, WM_SETFONT, (WPARAM)g.hUiFont, TRUE);

            HWND hOk = CreateWindowExW(0, L"BUTTON", L"确定", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                       S(190), S(82), S(72), S(28), hwnd, (HMENU)IDOK, cs->hInstance, nullptr);
            HWND hCancel = CreateWindowExW(0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE,
                                           S(272), S(82), S(72), S(28), hwnd, (HMENU)IDCANCEL, cs->hInstance, nullptr);
            SendMessageW(hOk, WM_SETFONT, (WPARAM)g.hUiFont, TRUE);
            SendMessageW(hCancel, WM_SETFONT, (WPARAM)g.hUiFont, TRUE);

            SetFocus(st->hEdit);
            size_t dot = st->result.rfind(L'.');
            SendMessageW(st->hEdit, EM_SETSEL, 0, dot == std::wstring::npos ? -1 : (LPARAM)dot);
            return 0;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORDLG: {
            HDC hdc = (HDC)wParam;
            SetTextColor(hdc, g.theme->text);
            SetBkColor(hdc, g.theme->panel);
            return (LRESULT)g.hBrushPanel;
        }
        case WM_CTLCOLOREDIT: {
            HDC hdc = (HDC)wParam;
            SetTextColor(hdc, g.theme->text);
            SetBkColor(hdc, g.theme->surface);
            return (LRESULT)g.hBrushSurface;
        }
        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK && st) {
                st->result = getWindowTextWStr(st->hEdit);
                st->accepted = true;
                st->done = true;
                DestroyWindow(hwnd);
                return 0;
            }
            if (LOWORD(wParam) == IDCANCEL && st) {
                st->done = true;
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        case WM_CLOSE:
            if (st) st->done = true;
            DestroyWindow(hwnd);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static bool showRenameDialog(HWND owner, const std::wstring& oldName, std::wstring& outName) {
    static bool registered = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = RenameDlgProc;
        wc.hInstance = hInst;
        wc.lpszClassName = L"OIDE_RenameDialog";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = g.hBrushPanel;
        RegisterClassExW(&wc);
        registered = true;
    }

    RenameDlgState st;
    st.result = oldName;

    RECT pr{};
    GetWindowRect(owner, &pr);
    int w = S(376), h = S(160);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;

    EnableWindow(owner, FALSE);
    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"OIDE_RenameDialog", L"重命名文件",
                               WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                               x, y, w, h, owner, nullptr, hInst, &st);

    MSG msg{};
    while (!st.done && GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_KEYDOWN) {
            if (msg.wParam == VK_RETURN) {
                SendMessageW(dlg, WM_COMMAND, IDOK, 0);
                continue;
            }
            if (msg.wParam == VK_ESCAPE) {
                SendMessageW(dlg, WM_COMMAND, IDCANCEL, 0);
                continue;
            }
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    if (st.accepted && !st.result.empty()) {
        outName = st.result;
        return true;
    }
    return false;
}

static void deleteWorkspaceFile(const fs::path& target) {
    std::wstring prompt = L"确定要永久删除 \"" + target.filename().wstring() + L"\" 及其关联样例吗？";
    if (MessageBoxW(g.hwnd, prompt.c_str(), L"删除确认", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    bool wasCurrent = (target == g.currentFile);
    std::error_code ec;
    fs::remove(target, ec);
    fs::remove(g.workspaceDir / L".oide-cases" / (target.filename().wstring() + L".in"), ec);
    fs::remove(g.workspaceDir / L".oide-cases" / (target.filename().wstring() + L".ans"), ec);
    fs::remove(g.workspaceDir / L".oide-build" / (target.stem().wstring() + L".exe"), ec);

    refreshFileList();
    if (wasCurrent) {
        g.dirty = false;
        if (!g.fileList.empty()) openFile(g.fileList[0]);
        else clearEditorWhenEmpty();
    } else {
        g.statusText = L"已删除 " + target.filename().wstring();
        InvalidateRect(g.hwnd, nullptr, FALSE);
    }
}

static void renameWorkspaceFile(const fs::path& target) {
    if (target == g.currentFile && g.dirty) saveCurrentFile();
    std::wstring newName;
    if (!showRenameDialog(g.hwnd, target.filename().wstring(), newName)) return;
    // 清理非法路径字符，仅取文件名
    fs::path clean = fs::path(newName).filename();
    if (clean.empty()) return;
    if (!clean.has_extension()) clean += L".cpp";
    fs::path dest = target.parent_path() / clean;
    if (dest == target) return;

    std::error_code ec;
    if (fs::exists(dest, ec)) {
        MessageBoxW(g.hwnd, L"已存在同名文件，请换一个名称。", L"重命名失败", MB_OK | MB_ICONINFORMATION);
        return;
    }
    fs::rename(target, dest, ec);
    if (ec) {
        MessageBoxW(g.hwnd, L"重命名失败，文件可能正被其他程序占用。", L"错误", MB_OK | MB_ICONERROR);
        return;
    }
    // 同步重命名关联样例文件
    fs::path casesDir = g.workspaceDir / L".oide-cases";
    if (fs::exists(casesDir / (target.filename().wstring() + L".in"), ec))
        fs::rename(casesDir / (target.filename().wstring() + L".in"), casesDir / (dest.filename().wstring() + L".in"), ec);
    if (fs::exists(casesDir / (target.filename().wstring() + L".ans"), ec))
        fs::rename(casesDir / (target.filename().wstring() + L".ans"), casesDir / (dest.filename().wstring() + L".ans"), ec);

    bool wasCurrent = (target == g.currentFile);
    refreshFileList();
    if (wasCurrent) {
        openFile(dest);
    } else {
        g.statusText = L"已重命名为 " + dest.filename().wstring();
        InvalidateRect(g.hwnd, nullptr, FALSE);
    }
}

static void duplicateWorkspaceFile(const fs::path& target) {
    if (target == g.currentFile && g.dirty) saveCurrentFile();
    std::wstring stem = target.stem().wstring();
    std::wstring ext = target.extension().wstring();
    std::error_code ec;
    for (int i = 1; i <= 999; ++i) {
        std::wstring suffix = (i == 1) ? L"_copy" : (L"_copy" + std::to_wstring(i));
        fs::path dest = target.parent_path() / (stem + suffix + ext);
        if (!fs::exists(dest, ec)) {
            fs::copy_file(target, dest, ec);
            refreshFileList();
            openFile(dest);
            return;
        }
    }
}

static void revealInExplorer(const fs::path& target) {
    std::wstring param = L"/select,\"" + target.wstring() + L"\"";
    ShellExecuteW(nullptr, L"open", L"explorer.exe", param.c_str(), nullptr, SW_SHOWNORMAL);
}

static void openFileDialog() {
    wchar_t fileBuf[MAX_PATH] = L"";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g.hwnd;
    ofn.lpstrFilter = L"C/C++ 源文件 (*.cpp;*.c;*.h)\0*.cpp;*.cc;*.c;*.h;*.hpp\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) {
        fs::path chosen(fileBuf);
        g.workspaceDir = chosen.parent_path();
        refreshFileList();
        openFile(chosen);
    }
}

static void checkFreopenWarning() {
    std::string code = getRichEditUtf8(g.hEditor);
    std::istringstream iss(code);
    std::string line;
    bool found = false;
    while (std::getline(iss, line)) {
        size_t p = line.find_first_not_of(" \t\r");
        if (p == std::string::npos) continue;
        if (line.compare(p, 2, "//") == 0) continue;
        if (line.find("freopen(") != std::string::npos || line.find("freopen (") != std::string::npos) {
            found = true;
            break;
        }
    }
    if (found != g.hasFreopen) {
        g.hasFreopen = found;
        InvalidateRect(g.hwnd, &g.rcStatusBar, FALSE);
    }
}

static void toggleCommentSelection() {
    if (!g.hEditor) return;
    CHARRANGE cr{};
    SendMessageW(g.hEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
    int firstLine = (int)SendMessageW(g.hEditor, EM_EXLINEFROMCHAR, 0, cr.cpMin);
    int lastLine = (int)SendMessageW(g.hEditor, EM_EXLINEFROMCHAR, 0, cr.cpMax);
    if (lastLine > firstLine && cr.cpMax == (LONG)SendMessageW(g.hEditor, EM_LINEINDEX, lastLine, 0)) {
        lastLine--;
    }

    int startChar = (int)SendMessageW(g.hEditor, EM_LINEINDEX, firstLine, 0);
    int lastStart = (int)SendMessageW(g.hEditor, EM_LINEINDEX, lastLine, 0);
    int lastLen = (int)SendMessageW(g.hEditor, EM_LINELENGTH, lastStart, 0);
    int endChar = lastStart + lastLen;

    CHARRANGE fullSel{ startChar, endChar };
    SendMessageW(g.hEditor, EM_EXSETSEL, 0, (LPARAM)&fullSel);

    std::wstring block(endChar - startChar + 1, L'\0');
    SendMessageW(g.hEditor, EM_GETSELTEXT, 0, (LPARAM)&block[0]);
    block.resize(wcslen(block.c_str()));

    // 按行拆开，判断是不是全部已经以 // 开头
    std::vector<std::wstring> lines;
    std::wstring cur;
    for (wchar_t ch : block) {
        if (ch == L'\r' || ch == L'\n') {
            lines.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(ch);
        }
    }
    lines.push_back(cur);

    bool allCommented = true;
    for (const auto& l : lines) {
        size_t p = l.find_first_not_of(L" \t");
        if (p != std::wstring::npos && l.compare(p, 2, L"//") != 0) {
            allCommented = false;
            break;
        }
    }

    std::wstring replaced;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (i) replaced += L"\r\n";
        std::wstring l = lines[i];
        size_t p = l.find_first_not_of(L" \t");
        if (p == std::wstring::npos) {
            replaced += l;
        } else if (allCommented) {
            if (l.compare(p, 3, L"// ") == 0) l.erase(p, 3);
            else if (l.compare(p, 2, L"//") == 0) l.erase(p, 2);
            replaced += l;
        } else {
            l.insert(p, L"// ");
            replaced += l;
        }
    }

    SendMessageW(g.hEditor, EM_REPLACESEL, TRUE, (LPARAM)replaced.c_str());
    recordUndoSnapshot(true);
    applyCppSyntaxHighlight();
    checkFreopenWarning();
}

static void insertSnippetAtCursor(const std::wstring& snippet) {
    if (!g.hEditor) return;
    recordUndoSnapshot(true);
    SendMessageW(g.hEditor, EM_REPLACESEL, TRUE, (LPARAM)snippet.c_str());
    recordUndoSnapshot(true);
    applyCppSyntaxHighlight();
    checkFreopenWarning();
    SetFocus(g.hEditor);
}

static void showSnippetMenu() {
    HMENU hMenu = CreatePopupMenu();
    AppendMenuW(hMenu, MF_STRING, 3001, L"标准竞赛框架 (bits/stdc++.h + 快关流)");
    AppendMenuW(hMenu, MF_STRING, 3002, L"freopen 文件读写 (自动匹配当前文件名)");
    AppendMenuW(hMenu, MF_STRING, 3003, L"快读快写模板 (getchar)");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, 3004, L"并查集 (DSU)");
    AppendMenuW(hMenu, MF_STRING, 3005, L"Dijkstra 单源最短路");
    AppendMenuW(hMenu, MF_STRING, 3006, L"线段树 (区间加 + 区间和)");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, 3007, L"对拍随机数据生成器框架 (mt19937)");

    POINT pt{};
    GetCursorPos(&pt);
    for (const auto& b : g.buttons) {
        if (b.id == BTN_SNIPPET) {
            pt = { b.rc.left, b.rc.bottom + S(2) };
            ClientToScreen(g.hwnd, &pt);
            break;
        }
    }
    SetForegroundWindow(g.hwnd);
    int cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_LEFTALIGN, pt.x, pt.y, 0, g.hwnd, nullptr);
    DestroyMenu(hMenu);

    std::wstring stem = g.currentFile.empty() ? L"test" : g.currentFile.stem().wstring();
    switch (cmd) {
        case 3001:
            insertSnippetAtCursor(
                L"#include <bits/stdc++.h>\r\nusing namespace std;\r\n\r\nint main() {\r\n"
                L"    ios::sync_with_stdio(false);\r\n    cin.tie(nullptr);\r\n\r\n    return 0;\r\n}\r\n");
            break;
        case 3002:
            insertSnippetAtCursor(
                L"freopen(\"" + stem + L".in\", \"r\", stdin);\r\n"
                L"freopen(\"" + stem + L".out\", \"w\", stdout);\r\n");
            break;
        case 3003:
            insertSnippetAtCursor(
                L"template<typename T>\r\ninline T read() {\r\n    T x = 0, f = 1; char ch = getchar();\r\n"
                L"    while (ch < '0' || ch > '9') { if (ch == '-') f = -1; ch = getchar(); }\r\n"
                L"    while (ch >= '0' && ch <= '9') { x = x * 10 + (ch ^ 48); ch = getchar(); }\r\n"
                L"    return x * f;\r\n}\r\n");
            break;
        case 3004:
            insertSnippetAtCursor(
                L"struct DSU {\r\n    vector<int> fa;\r\n    DSU(int n) : fa(n + 1) { iota(fa.begin(), fa.end(), 0); }\r\n"
                L"    int find(int x) { return fa[x] == x ? x : fa[x] = find(fa[x]); }\r\n"
                L"    bool unite(int a, int b) {\r\n        a = find(a); b = find(b);\r\n"
                L"        if (a == b) return false;\r\n        fa[a] = b; return true;\r\n    }\r\n};\r\n");
            break;
        case 3005:
            insertSnippetAtCursor(
                L"const long long INF = 1e18;\r\nvector<long long> dijkstra(int n, int s, const vector<vector<pair<int,int>>>& g) {\r\n"
                L"    vector<long long> d(n + 1, INF);\r\n"
                L"    priority_queue<pair<long long,int>, vector<pair<long long,int>>, greater<pair<long long,int>>> pq;\r\n"
                L"    d[s] = 0; pq.push({0, s});\r\n"
                L"    while (!pq.empty()) {\r\n        auto cur = pq.top(); pq.pop();\r\n"
                L"        if (cur.first > d[cur.second]) continue;\r\n"
                L"        for (auto &e : g[cur.second]) {\r\n"
                L"            if (d[cur.second] + e.second < d[e.first]) {\r\n"
                L"                d[e.first] = d[cur.second] + e.second;\r\n"
                L"                pq.push({d[e.first], e.first});\r\n"
                L"            }\r\n        }\r\n    }\r\n    return d;\r\n}\r\n");
            break;
        case 3006:
            insertSnippetAtCursor(
                L"struct SegTree {\r\n    int n; vector<long long> sum, tag;\r\n"
                L"    SegTree(int n) : n(n), sum(4 * n + 5), tag(4 * n + 5) {}\r\n"
                L"    void push(int p, int l, int r) {\r\n        if (!tag[p]) return;\r\n        int m = (l + r) >> 1;\r\n"
                L"        sum[p<<1] += tag[p] * (m - l + 1); tag[p<<1] += tag[p];\r\n"
                L"        sum[p<<1|1] += tag[p] * (r - m); tag[p<<1|1] += tag[p];\r\n"
                L"        tag[p] = 0;\r\n    }\r\n"
                L"    void add(int p, int l, int r, int ql, int qr, long long v) {\r\n"
                L"        if (ql <= l && r <= qr) { sum[p] += v * (r - l + 1); tag[p] += v; return; }\r\n"
                L"        push(p, l, r); int m = (l + r) >> 1;\r\n"
                L"        if (ql <= m) add(p<<1, l, m, ql, qr, v);\r\n"
                L"        if (qr > m) add(p<<1|1, m + 1, r, ql, qr, v);\r\n"
                L"        sum[p] = sum[p<<1] + sum[p<<1|1];\r\n    }\r\n"
                L"    long long query(int p, int l, int r, int ql, int qr) {\r\n"
                L"        if (ql <= l && r <= qr) return sum[p];\r\n"
                L"        push(p, l, r); int m = (l + r) >> 1; long long res = 0;\r\n"
                L"        if (ql <= m) res += query(p<<1, l, m, ql, qr);\r\n"
                L"        if (qr > m) res += query(p<<1|1, m + 1, r, ql, qr);\r\n"
                L"        return res;\r\n    }\r\n};\r\n");
            break;
        case 3007:
            insertSnippetAtCursor(
                L"#include <bits/stdc++.h>\r\nusing namespace std;\r\n\r\nint main() {\r\n"
                L"    mt19937_64 rng(chrono::steady_clock::now().time_since_epoch().count());\r\n"
                L"    auto rnd = [&](long long l, long long r) { return l + (long long)(rng() % (r - l + 1)); };\r\n"
                L"    long long a = rnd(1, 1000), b = rnd(1, 1000);\r\n"
                L"    cout << a << ' ' << b << '\\n';\r\n    return 0;\r\n}\r\n");
            break;
        default: break;
    }
}

struct StressJob {
    HWND hwnd;
    CompilerInfo compiler;
    fs::path workspaceDir;
    fs::path stdFile;
    fs::path bruteFile;
    fs::path genFile;
    int presetIdx;
    int rounds;
};

static DWORD WINAPI asyncStressThread(LPVOID param) {
    auto* job = (StressJob*)param;
    auto* sr = new StressResult();
    sr->totalRounds = job->rounds;

    fs::path buildDir = job->workspaceDir / L".oide-build";
    std::error_code ec;
    fs::create_directories(buildDir, ec);
    fs::path stdExe = buildDir / L"__stress_std.exe";
    fs::path bruteExe = buildDir / L"__stress_brute.exe";
    fs::path genExe = buildDir / L"__stress_gen.exe";

    std::wstring err;
    if (!compileHelperForStress(job->compiler, job->stdFile, stdExe, job->workspaceDir, job->presetIdx, err) ||
        !compileHelperForStress(job->compiler, job->bruteFile, bruteExe, job->workspaceDir, job->presetIdx, err) ||
        !compileHelperForStress(job->compiler, job->genFile, genExe, job->workspaceDir, job->presetIdx, err)) {
        sr->compileError = true;
        sr->message = err;
        PostMessageW(job->hwnd, WM_APP_STRESS_DONE, 0, (LPARAM)sr);
        delete job;
        return 0;
    }

    for (int round = 1; round <= job->rounds; ++round) {
        if (g.stressCancel.load()) {
            sr->stoppedByUser = true;
            sr->message = L"已手动停止（已通过 " + std::to_wstring(sr->passedCount) + L" 组）。";
            break;
        }
        PostMessageW(job->hwnd, WM_APP_STRESS_PROGRESS, (WPARAM)round, (LPARAM)job->rounds);

        ProcResult gRes = runWin32Process(L"\"" + genExe.wstring() + L"\"", job->workspaceDir, "", 2000);
        if (!gRes.started || gRes.exitCode != 0 || gRes.timedOut) {
            sr->foundHack = true;
            sr->message = L"第 " + std::to_wstring(round) + L" 组：数据生成器运行异常！";
            break;
        }
        ProcResult bRes = runWin32Process(L"\"" + bruteExe.wstring() + L"\"", job->workspaceDir, gRes.stdoutStr, 2000);
        ProcResult sRes = runWin32Process(L"\"" + stdExe.wstring() + L"\"", job->workspaceDir, gRes.stdoutStr, 1500);

        if (sRes.timedOut || sRes.exitCode != 0) {
            sr->foundHack = true;
            sr->hackInput = gRes.stdoutStr;
            sr->bruteOutput = bRes.stdoutStr;
            sr->stdOutput = sRes.timedOut ? "[TLE > 1500ms]" : ("[RE exit=" + std::to_string(sRes.exitCode) + "]");
            sr->message = L"第 " + std::to_wstring(round) + L" 组拍出异常（" + (sRes.timedOut ? L"TLE" : L"RE") + L"）！已自动载入样例框。";
            break;
        }
        if (normalizeOIOutput(sRes.stdoutStr) != normalizeOIOutput(bRes.stdoutStr)) {
            sr->foundHack = true;
            sr->hackInput = gRes.stdoutStr;
            sr->bruteOutput = bRes.stdoutStr;
            sr->stdOutput = sRes.stdoutStr;
            sr->message = L"第 " + std::to_wstring(round) + L" 组拍出 WA！Hack 数据已自动载入「样例评测」面板。";
            break;
        }
        sr->passedCount = round;
    }

    if (!sr->foundHack && !sr->stoppedByUser && !sr->compileError) {
        sr->finished = true;
        sr->message = L"✓ 全部 " + std::to_wstring(sr->passedCount) + L" 组随机数据对拍通过（未发现差异）！";
    }
    PostMessageW(job->hwnd, WM_APP_STRESS_DONE, 0, (LPARAM)sr);
    delete job;
    return 0;
}

static void toggleStressTest() {
    if (g.stressRunning) {
        g.stressCancel.store(true);
        return;
    }
    if (g.dirty) saveCurrentFile();
    std::wstring stdName = getWindowTextWStr(g.hStressStd);
    std::wstring bruteName = getWindowTextWStr(g.hStressBrute);
    std::wstring genName = getWindowTextWStr(g.hStressGen);
    if (stdName.empty() && !g.currentFile.empty()) {
        stdName = g.currentFile.filename().wstring();
        SetWindowTextW(g.hStressStd, stdName.c_str());
    }
    if (stdName.empty() || bruteName.empty() || genName.empty()) {
        SetWindowTextW(g.hStressLog, L"请填写正解 (std)、暴力 (brute) 和数据生成器 (gen) 的文件名（均位于当前工作区目录）。");
        return;
    }
    g.stressRunning = true;
    g.stressCancel.store(false);
    SetWindowTextW(g.hStressLog, L"正在编译正解、暴力与数据生成器...");
    layoutAll();

    auto* job = new StressJob{
        g.hwnd,
        g.compiler,
        g.workspaceDir,
        g.workspaceDir / fs::path(stdName).filename(),
        g.workspaceDir / fs::path(bruteName).filename(),
        g.workspaceDir / fs::path(genName).filename(),
        g.presetIdx,
        100
    };
    HANDLE th = CreateThread(nullptr, 0, asyncStressThread, job, 0, nullptr);
    if (th) CloseHandle(th);
}

// ===================== AI API 配置弹窗与异步请求 =====================
struct AiConfigDlgState {
    HWND hUrl = nullptr;
    HWND hKey = nullptr;
    HWND hModel = nullptr;
    AiConfig cfg;
    bool accepted = false;
    bool done = false;
};

static LRESULT CALLBACK AiConfigDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* st = (AiConfigDlgState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            auto* cs = (CREATESTRUCTW*)lParam;
            st = (AiConfigDlgState*)cs->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            applyDwmTheme(hwnd, g.theme->isDark);

            auto mkLbl = [&](const wchar_t* text, int y) {
                HWND h = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE,
                                         S(16), y, S(420), S(18), hwnd, nullptr, cs->hInstance, nullptr);
                SendMessageW(h, WM_SETFONT, (WPARAM)g.hUiFont, TRUE);
            };
            auto mkEdit = [&](const std::wstring& val, int y, int id, bool pwd = false) {
                DWORD style = WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | (pwd ? ES_PASSWORD : 0);
                HWND h = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", val.c_str(), style,
                                         S(16), y, S(428), S(26), hwnd, (HMENU)(INT_PTR)id, cs->hInstance, nullptr);
                SendMessageW(h, WM_SETFONT, (WPARAM)g.hSmallCodeFont, TRUE);
                return h;
            };

            mkLbl(L"API 接口地址 (兼容 DeepSeek / OpenAI / 硅基流动 / 本地 Ollama)：", S(12));
            st->hUrl = mkEdit(st->cfg.url, S(34), 201);

            mkLbl(L"API Key (保存在本地 .oide-ai.cfg)：", S(70));
            st->hKey = mkEdit(st->cfg.apiKey, S(92), 202, true);

            mkLbl(L"模型名称 (如 deepseek-chat / deepseek-reasoner / gpt-4o-mini)：", S(128));
            st->hModel = mkEdit(st->cfg.model, S(150), 203);

            HWND hOk = CreateWindowExW(0, L"BUTTON", L"保存配置", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                       S(276), S(194), S(80), S(28), hwnd, (HMENU)IDOK, cs->hInstance, nullptr);
            HWND hCancel = CreateWindowExW(0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE,
                                           S(364), S(194), S(80), S(28), hwnd, (HMENU)IDCANCEL, cs->hInstance, nullptr);
            SendMessageW(hOk, WM_SETFONT, (WPARAM)g.hUiFont, TRUE);
            SendMessageW(hCancel, WM_SETFONT, (WPARAM)g.hUiFont, TRUE);
            SetFocus(st->hKey);
            return 0;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORDLG: {
            HDC hdc = (HDC)wParam;
            SetTextColor(hdc, g.theme->text);
            SetBkColor(hdc, g.theme->panel);
            return (LRESULT)g.hBrushPanel;
        }
        case WM_CTLCOLOREDIT: {
            HDC hdc = (HDC)wParam;
            SetTextColor(hdc, g.theme->text);
            SetBkColor(hdc, g.theme->surface);
            return (LRESULT)g.hBrushSurface;
        }
        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK && st) {
                st->cfg.url = getWindowTextWStr(st->hUrl);
                st->cfg.apiKey = getWindowTextWStr(st->hKey);
                st->cfg.model = getWindowTextWStr(st->hModel);
                st->accepted = true;
                st->done = true;
                DestroyWindow(hwnd);
                return 0;
            }
            if (LOWORD(wParam) == IDCANCEL && st) {
                st->done = true;
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        case WM_CLOSE:
            if (st) st->done = true;
            DestroyWindow(hwnd);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void showAiConfigDialog() {
    static bool registered = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = AiConfigDlgProc;
        wc.hInstance = hInst;
        wc.lpszClassName = L"OIDE_AiConfigDialog";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = g.hBrushPanel;
        RegisterClassExW(&wc);
        registered = true;
    }

    AiConfigDlgState st;
    st.cfg = g.aiConfig;

    RECT pr{};
    GetWindowRect(g.hwnd, &pr);
    int w = S(476), h = S(272);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;

    EnableWindow(g.hwnd, FALSE);
    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"OIDE_AiConfigDialog", L"AI 接口配置 (DeepSeek / OpenAI 兼容)",
                               WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                               x, y, w, h, g.hwnd, nullptr, hInst, &st);

    MSG msg{};
    while (!st.done && GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_KEYDOWN) {
            if (msg.wParam == VK_RETURN) { SendMessageW(dlg, WM_COMMAND, IDOK, 0); continue; }
            if (msg.wParam == VK_ESCAPE) { SendMessageW(dlg, WM_COMMAND, IDCANCEL, 0); continue; }
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    EnableWindow(g.hwnd, TRUE);
    SetForegroundWindow(g.hwnd);
    if (st.accepted) {
        g.aiConfig = st.cfg;
        saveAiConfig(g.exeDir, g.aiConfig);
        SetWindowTextW(g.hAiOutput, (L"✓ 已保存 AI 配置！\r\n当前模型：" + g.aiConfig.model +
                                     L"\r\n现在可以点击上方「🔍 查错」分析当前代码，或粘贴题目后点击「💡 思路」。").c_str());
    }
}

struct AiJob {
    HWND hwnd;
    AiConfig cfg;
    std::string sysPrompt;
    std::string userPrompt;
};

static DWORD WINAPI asyncAiThread(LPVOID param) {
    auto* job = (AiJob*)param;
    auto* resp = new AiResponse(callOpenAiCompatibleApi(job->cfg, job->sysPrompt, job->userPrompt));
    HWND hwnd = job->hwnd;
    delete job;
    PostMessageW(hwnd, WM_APP_AI_DONE, 0, (LPARAM)resp);
    return 0;
}

// mode: 0 = 查错分析, 1 = 题目思路指导, 2 = 自由提问
static void triggerAiRequest(int mode) {
    if (g.aiBusy) return;
    g.rightTab = 4;
    g.showRight = true;

    std::string code = getRichEditUtf8(g.hEditor);
    std::string userNote = wideToUtf8(getWindowTextWStr(g.hAiPrompt));
    std::string compileLog = wideToUtf8(getWindowTextWStr(g.hLog));
    std::string sampleIn = wideToUtf8(getWindowTextWStr(g.hInput));
    std::string sampleExp = wideToUtf8(getWindowTextWStr(g.hExpected));
    std::string sampleAct = wideToUtf8(getWindowTextWStr(g.hActual));

    if (mode == 0 && code.empty()) {
        SetWindowTextW(g.hAiOutput, L"当前编辑器里还没有代码，请先写或打开一段 C++ 代码再点击「🔍 查错」。");
        return;
    }
    if ((mode == 1 || mode == 2) && userNote.empty()) {
        SetWindowTextW(g.hAiOutput, mode == 1
            ? L"请先在下方输入框粘贴题目描述，再点击「💡 思路」让 AI 为你分析解法。"
            : L"请先在下方输入框写下你的问题，再点击「▶ 发送给 AI」。");
        SetFocus(g.hAiPrompt);
        return;
    }

    std::string sysPrompt;
    std::ostringstream up;
    if (mode == 0) {
        sysPrompt = "你是一名经验丰富的信息学奥赛（CSP/NOIP/NOI）金牌教练。请直接、精准地帮学生找出 C++ 代码中的语法错误、逻辑漏洞、边界情况、数组越界、数据类型溢出（如 int 溢应开 long long）或复杂度超时问题。用简洁清晰的中文分点说明：1.核心问题定位 2.修改建议 3.关键修复代码片段。";
        up << "请帮我分析以下 C++ 代码中的错误：\n```cpp\n" << code << "\n```\n";
        if (!compileLog.empty()) up << "\n【最近编译日志】\n" << compileLog << "\n";
        if (!sampleIn.empty() || !sampleExp.empty() || !sampleAct.empty()) {
            up << "\n【最近样例运行情况】\n输入:\n" << sampleIn << "\n期望输出:\n" << sampleExp << "\n实际输出:\n" << sampleAct << "\n";
        }
        if (!userNote.empty()) up << "\n【补充说明】\n" << userNote << "\n";
    } else if (mode == 1) {
        sysPrompt = "你是一名善于启发式教学的信息学奥赛（OI）教练。当学生给出题目描述时，请不要直接只甩完整答案，而是按步骤清晰指导：1.题目核心转化与突破口 2.推荐算法与数据结构 3.关键状态/转移或流程步骤 4.时间与空间复杂度分析 5.常见坑点（如开 long long、多测清空、边界）。用简洁中文回答。";
        up << "【题目描述】\n" << userNote << "\n";
        if (!code.empty()) up << "\n【我目前已写的代码】\n```cpp\n" << code << "\n```\n";
    } else {
        sysPrompt = "你是一名信息学奥赛（OI/C++）助教，回答简洁、准确、重点突出。";
        up << userNote << "\n";
        if (!code.empty()) up << "\n【当前编辑器代码参考】\n```cpp\n" << code << "\n```\n";
    }

    g.aiBusy = true;
    g.rightTab = 4;
    g.showRight = true;
    SetWindowTextW(g.hAiOutput, (L"正在请求 " + g.aiConfig.model + L" 分析中，请稍候...").c_str());
    g.statusText = L"AI 正在思考分析...";
    layoutAll();

    auto* job = new AiJob{ g.hwnd, g.aiConfig, sysPrompt, up.str() };
    HANDLE th = CreateThread(nullptr, 0, asyncAiThread, job, 0, nullptr);
    if (th) CloseHandle(th);
}

// ===================== 原生 GDB 调试器控制与行号跳转 =====================
static void jumpEditorToLine(int line1Based) {
    if (!g.hEditor || line1Based <= 0) return;
    int total = (int)SendMessageW(g.hEditor, EM_GETLINECOUNT, 0, 0);
    int idx = std::max(0, std::min(total - 1, line1Based - 1));
    int charPos = (int)SendMessageW(g.hEditor, EM_LINEINDEX, idx, 0);
    CHARRANGE cr{ charPos, charPos };
    SendMessageW(g.hEditor, EM_EXSETSEL, 0, (LPARAM)&cr);
    SendMessageW(g.hEditor, EM_SCROLLCARET, 0, 0);
    updateCursorStatus();
}

static void toggleBreakpointAtLine(int line1Based) {
    if (line1Based <= 0) return;
    bool added = false;
    if (g.breakpoints.count(line1Based)) {
        g.breakpoints.erase(line1Based);
        added = false;
    } else {
        g.breakpoints.insert(line1Based);
        added = true;
    }
    if (g.gdb.isRunning() && g.gdb.isPaused()) {
        g.gdb.syncBreakpointLive(line1Based, added);
    }
    InvalidateRect(g.hwnd, &g.rcGutter, FALSE);
}

static void addWatchExpression() {
    if (!g.hDbgWatch) return;
    std::string expr = wideToUtf8(getWindowTextWStr(g.hDbgWatch));
    size_t s = expr.find_first_not_of(" \t\r\n");
    if (s == std::string::npos) return;
    size_t e = expr.find_last_not_of(" \t\r\n");
    expr = expr.substr(s, e - s + 1);
    if (std::find(g.watchExprs.begin(), g.watchExprs.end(), expr) == g.watchExprs.end()) {
        g.watchExprs.push_back(expr);
    }
    SetWindowTextW(g.hDbgWatch, L"");
    if (g.gdb.isRunning() && g.gdb.isPaused()) {
        g.gdb.setWatchesAndRefresh(g.watchExprs);
    } else {
        std::wostringstream oss;
        oss << L"【已添加监视（启动调试后实时求值）】\r\n";
        for (const auto& w : g.watchExprs) oss << L"  • " << utf8ToWide(w) << L"\r\n";
        SetWindowTextW(g.hDbgVars, oss.str().c_str());
    }
}

static void clearWatchExpressions() {
    g.watchExprs.clear();
    if (g.gdb.isRunning() && g.gdb.isPaused()) {
        g.gdb.setWatchesAndRefresh(g.watchExprs);
    } else {
        SetWindowTextW(g.hDbgVars, L"已清空自定义监视表达式。");
    }
}

static void stopDebugSession() {
    g.gdb.stop();
    g.debugCurrentLine = -1;
    g.debugCrashed = false;
    g.debugStatus = L"调试已停止 · 按 F5 重新启动";
    g.statusText = g.debugStatus;
    layoutAll();
}

static DWORD WINAPI asyncCompileThread(LPVOID param);

static void triggerStartOrContinueDebug() {
    if (g.currentFile.empty() || g.busy) return;
    if (g.gdb.isRunning()) {
        if (g.gdb.isPaused()) {
            g.debugStatus = L"正在继续运行...";
            g.gdb.continueRun();
            InvalidateRect(g.hwnd, &g.rcRightPanel, FALSE);
        }
        return;
    }
    if (g.gdbPath.empty()) {
        g.rightTab = 2;
        g.showRight = true;
        g.debugStatus = L"未检测到 gdb.exe，请确保 MinGW bin 目录下包含 gdb.exe";
        SetWindowTextW(g.hDbgVars, g.debugStatus.c_str());
        layoutAll();
        startAnim();
        return;
    }
    // 异步以 Debug (-g -O0 -DLOCAL) 编译并在回调中启动 GDB
    saveCurrentFile();
    g.busy = true;
    g.errorLine = -1;
    g.rightTab = 2;
    g.showRight = true;
    g.debugStatus = L"正在以 Debug (-g -O0 -DLOCAL) 编译并启动 GDB...";
    g.statusText = g.debugStatus;
    layoutAll();
    startAnim();

    auto* job = new AsyncJob{
        g.hwnd,
        g.compiler,
        g.currentFile,
        g.workspaceDir,
        3, // 强制使用 Debug (-g -O0 -Wall -Wextra -DLOCAL)
        3, // mode 3 = 编译后启动 GDB 调试
        wideToUtf8(getWindowTextWStr(g.hInput)),
        ""
    };
    HANDLE th = CreateThread(nullptr, 0, asyncCompileThread, job, 0, nullptr);
    if (th) CloseHandle(th);
}

// ===================== 后台异步编译与评测 =====================
static DWORD WINAPI asyncCompileThread(LPVOID param) {
    auto* job = (AsyncJob*)param;
    auto* verdict = new RunVerdict(compileAndOptionallyRun(
        job->compiler,
        job->srcPath,
        job->workspaceDir,
        job->presetIdx,
        job->mode == 1,
        job->input,
        job->expected,
        1500
    ));
    int mode = job->mode;
    HWND hwnd = job->hwnd;
    fs::path ws = job->workspaceDir;
    std::wstring title = job->srcPath.filename().wstring();
    delete job;

    if (mode == 2 && verdict->compiled) {
        launchExternalConsole(verdict->exePath, ws, title);
    }
    PostMessageW(hwnd, WM_APP_RUN_DONE, (WPARAM)mode, (LPARAM)verdict);
    return 0;
}

static void triggerAction(int mode) {
    if (g.busy || g.currentFile.empty()) return;
    if (g.gdb.isRunning()) g.gdb.stop();
    g.debugCurrentLine = -1;
    g.errorLine = -1;
    saveCurrentFile();
    g.busy = true;
    g.statusText = (mode == 0) ? L"正在编译 (F9)..." : (mode == 2 ? L"正在编译并启动控制台 (F10)..." : L"正在编译并评测样例 (F11)...");
    InvalidateRect(g.hwnd, &g.rcTopBar, FALSE);
    InvalidateRect(g.hwnd, &g.rcRightPanel, FALSE);
    InvalidateRect(g.hwnd, &g.rcStatusBar, FALSE);

    auto* job = new AsyncJob{
        g.hwnd,
        g.compiler,
        g.currentFile,
        g.workspaceDir,
        g.presetIdx,
        mode,
        wideToUtf8(getWindowTextWStr(g.hInput)),
        wideToUtf8(getWindowTextWStr(g.hExpected))
    };
    HANDLE th = CreateThread(nullptr, 0, asyncCompileThread, job, 0, nullptr);
    if (th) CloseHandle(th);
}

// ===================== 布局计算 =====================
static void layoutAll() {
    RECT rc{};
    GetClientRect(g.hwnd, &rc);
    int W = rc.right - rc.left;
    int H = rc.bottom - rc.top;

    int topH = S(48);
    int statusH = S(28);
    if (!g.animPanelsInited) {
        g.animLeftW = g.showLeft ? (float)S(204) : 0.0f;
        g.animRightW = g.showRight ? (float)S(368) : 0.0f;
        g.animPanelsInited = true;
    }
    int leftW = (int)std::round(g.animLeftW);
    int rightW = (int)std::round(g.animRightW);
    int gutterW = S(56);

    g.rcTopBar = { 0, 0, W, topH };
    g.rcStatusBar = { 0, H - statusH, W, H };
    g.rcLeftBar = { 0, topH, leftW, H - statusH };
    g.rcRightPanel = { W - rightW, topH, W, H - statusH };

    int editorLeft = leftW;
    int editorRight = std::max(editorLeft + gutterW + S(100), W - rightW);
    g.rcGutter = { editorLeft, topH, editorLeft + gutterW, H - statusH };
    g.rcEditor = { editorLeft + gutterW, topH, editorRight, H - statusH };

    if (g.hEditor) {
        MoveWindow(g.hEditor, g.rcEditor.left, g.rcEditor.top,
                   g.rcEditor.right - g.rcEditor.left, g.rcEditor.bottom - g.rcEditor.top, TRUE);
    }

    // 顶部栏按钮布局（48px 现代 Fluent 工具栏）
    g.buttons.clear();
    int pad = S(10);
    int btnH = S(30);
    int btnY = (topH - btnH) / 2;
    int x = S(44); // 预留左侧品牌徽章位

    auto addLeftBtn = [&](ButtonId id, const std::wstring& txt, int w, bool active = false) {
        g.buttons.push_back({ id, { x, btnY, x + w, btnY + btnH }, txt, false, active });
        x += w + S(6);
    };

    addLeftBtn(BTN_SIDEBAR, L"≡", S(30), g.showLeft);
    addLeftBtn(BTN_NEW, L"+ 新建", S(62));
    addLeftBtn(BTN_OPEN, L"打开", S(50));
    addLeftBtn(BTN_SAVE, L"保存", S(50));
    addLeftBtn(BTN_SNIPPET, L"模板 ▾", S(62));

    int rx = W - pad;
    auto addRightBtn = [&](ButtonId id, const std::wstring& txt, int w, bool accent = false, bool active = false) {
        rx -= w;
        g.buttons.push_back({ id, { rx, btnY, rx + w, btnY + btnH }, txt, accent, active });
        rx -= S(6);
    };

    addRightBtn(BTN_RIGHT, L"▤", S(30), false, g.showRight);
    addRightBtn(BTN_ZEN, g.zenMode ? L"退出禅" : L"禅模式", S(58), false, g.zenMode);
    addRightBtn(BTN_THEME, g.theme->isDark ? L"☀ 浅色" : L"☾ 深色", S(60));
    addRightBtn(BTN_RUN, g.busy ? L"运行中..." : L"▶ 评测 F11", S(94), true);
    addRightBtn(BTN_DEBUG, g.gdb.isRunning() ? L"继续 F5" : L"调试 F5", S(66), false, g.gdb.isRunning());
    addRightBtn(BTN_CONSOLE, L"终端 F10", S(66));
    addRightBtn(BTN_COMPILE, L"编译 F9", S(60));
    addRightBtn(BTN_PRESET, PRESETS[g.presetIdx].label, S(136));

    // 右侧栏子控件布局
    if (rightW >= S(260)) {
        int px = g.rcRightPanel.left + S(14);
        int pw = rightW - S(28);
        int py = topH + S(12);

        int tabH = S(28);
        g.rcRTabTrack = { px, py, px + pw, py + tabH + S(4) };
        int tw = (pw - S(4)) / 5;
        g.buttons.push_back({ BTN_RTAB_CASES,  { px + S(2),          py + S(2), px + S(2) + tw,     py + S(2) + tabH }, L"样例", false, g.rightTab == 0 });
        g.buttons.push_back({ BTN_RTAB_LOG,    { px + S(2) + tw,     py + S(2), px + S(2) + tw * 2, py + S(2) + tabH }, L"日志", false, g.rightTab == 1 });
        g.buttons.push_back({ BTN_RTAB_DEBUG,  { px + S(2) + tw * 2, py + S(2), px + S(2) + tw * 3, py + S(2) + tabH }, L"调试", false, g.rightTab == 2 });
        g.buttons.push_back({ BTN_RTAB_STRESS, { px + S(2) + tw * 3, py + S(2), px + S(2) + tw * 4, py + S(2) + tabH }, L"对拍", false, g.rightTab == 3 });
        g.buttons.push_back({ BTN_RTAB_AI,     { px + S(2) + tw * 4, py + S(2), px + pw - S(2),     py + S(2) + tabH }, L"AI",   false, g.rightTab == 4 });
        py += tabH + S(14);

        g.rcVerdict = { px, py, px + pw, py + S(36) };
        if (g.rightTab != 4) py += S(46);

        int availH = (H - statusH - S(14)) - py;
        auto showStressCtrls = [&](bool show) {
            int cmd = show ? SW_SHOW : SW_HIDE;
            ShowWindow(g.hStressStd, cmd);
            ShowWindow(g.hStressBrute, cmd);
            ShowWindow(g.hStressGen, cmd);
            ShowWindow(g.hStressLog, cmd);
        };
        auto showAiCtrls = [&](bool show) {
            int cmd = show ? SW_SHOW : SW_HIDE;
            ShowWindow(g.hAiOutput, cmd);
            ShowWindow(g.hAiPrompt, cmd);
        };
        auto showDbgCtrls = [&](bool show) {
            int cmd = show ? SW_SHOW : SW_HIDE;
            ShowWindow(g.hDbgWatch, cmd);
            ShowWindow(g.hDbgVars, cmd);
            ShowWindow(g.hDbgStack, cmd);
        };

        int cardPad = S(5);
        if (g.rightTab == 0) {
            ShowWindow(g.hLog, SW_HIDE);
            showDbgCtrls(false);
            showStressCtrls(false);
            showAiCtrls(false);
            ShowWindow(g.hInput, SW_SHOW);
            ShowWindow(g.hExpected, SW_SHOW);
            ShowWindow(g.hActual, SW_SHOW);

            int slotH = S(24);
            int sw = S(66);
            g.rcSlotTrack = { px, py, px + sw * 3 + S(4), py + slotH + S(4) };
            g.buttons.push_back({ BTN_SAMPLE_1, { px + S(2), py + S(2), px + S(2) + sw, py + S(2) + slotH }, L"样例 #1", false, g.sampleSlot == 0 });
            g.buttons.push_back({ BTN_SAMPLE_2, { px + S(2) + sw, py + S(2), px + S(2) + sw * 2, py + S(2) + slotH }, L"样例 #2", false, g.sampleSlot == 1 });
            g.buttons.push_back({ BTN_SAMPLE_3, { px + S(2) + sw * 2, py + S(2), px + S(2) + sw * 3, py + S(2) + slotH }, L"样例 #3", false, g.sampleSlot == 2 });
            g.buttons.push_back({ BTN_SAMPLE_CLEAR, { px + pw - S(52), py + S(1), px + pw, py + slotH + S(3) }, L"清空", false, false });
            py += slotH + S(14);
            availH -= (slotH + S(14));

            int labelH = S(20);
            int gap = S(14);
            int boxH = std::max(S(44), (availH - labelH * 3 - gap * 2) / 3);

            MoveWindow(g.hInput, px + cardPad, py + labelH + cardPad, pw - cardPad * 2, boxH - cardPad * 2, TRUE);
            MoveWindow(g.hExpected, px + cardPad, py + labelH + boxH + gap + labelH + cardPad, pw - cardPad * 2, boxH - cardPad * 2, TRUE);
            MoveWindow(g.hActual, px + cardPad, py + (labelH + boxH + gap) * 2 + labelH + cardPad, pw - cardPad * 2, std::max(S(40), availH - (labelH + boxH + gap) * 2 - labelH - cardPad * 2), TRUE);
        } else if (g.rightTab == 1) {
            ShowWindow(g.hInput, SW_HIDE);
            ShowWindow(g.hExpected, SW_HIDE);
            ShowWindow(g.hActual, SW_HIDE);
            showDbgCtrls(false);
            showStressCtrls(false);
            showAiCtrls(false);
            ShowWindow(g.hLog, SW_SHOW);
            MoveWindow(g.hLog, px + cardPad, py + cardPad, pw - cardPad * 2, std::max(S(80), availH - cardPad * 2), TRUE);
        } else if (g.rightTab == 2) {
            ShowWindow(g.hInput, SW_HIDE);
            ShowWindow(g.hExpected, SW_HIDE);
            ShowWindow(g.hActual, SW_HIDE);
            ShowWindow(g.hLog, SW_HIDE);
            showStressCtrls(false);
            showAiCtrls(false);
            showDbgCtrls(true);

            // 调试控制按钮行：开始/继续 | 跳过 F8 | 步入 F7 | 跳出 | 停止
            int dy = py;
            int bw5 = (pw - S(20)) / 5;
            g.buttons.push_back({ BTN_DBG_START, { px,                  dy, px + bw5,             dy + S(28) }, g.gdb.isRunning() ? L"▶ 继续" : L"▶ 调试", true });
            g.buttons.push_back({ BTN_DBG_NEXT,  { px + (bw5 + S(5)),   dy, px + bw5 * 2 + S(5),  dy + S(28) }, L"跳过 F8", false });
            g.buttons.push_back({ BTN_DBG_STEP,  { px + (bw5 + S(5))*2, dy, px + bw5 * 3 + S(10), dy + S(28) }, L"步入 F7", false });
            g.buttons.push_back({ BTN_DBG_OUT,   { px + (bw5 + S(5))*3, dy, px + bw5 * 4 + S(15), dy + S(28) }, L"跳出",    false });
            g.buttons.push_back({ BTN_DBG_STOP,  { px + (bw5 + S(5))*4, dy, px + pw,              dy + S(28) }, L"■ 停止",  false });
            dy += S(38);

            // 自定义监视输入行
            int watchBtnW = S(58);
            int clrBtnW = S(44);
            int watchEditW = pw - watchBtnW - clrBtnW - S(12);
            MoveWindow(g.hDbgWatch, px + cardPad, dy + S(3), watchEditW - cardPad * 2, S(22), TRUE);
            g.buttons.push_back({ BTN_DBG_ADD_WATCH, { px + watchEditW + S(6), dy, px + watchEditW + S(6) + watchBtnW, dy + S(28) }, L"+ 监视", false });
            g.buttons.push_back({ BTN_DBG_CLR_WATCH, { px + pw - clrBtnW, dy, px + pw, dy + S(28) }, L"清空", false });
            dy += S(38);

            int remH = (H - statusH - S(14)) - dy;
            int lblH = S(20);
            int gap = S(14);
            int varsH = std::max(S(80), (remH - lblH * 2 - gap) * 55 / 100);
            int stackH = std::max(S(70), remH - lblH * 2 - gap - varsH);

            MoveWindow(g.hDbgVars, px + cardPad, dy + lblH + cardPad, pw - cardPad * 2, varsH - cardPad * 2, TRUE);
            MoveWindow(g.hDbgStack, px + cardPad, dy + lblH + varsH + gap + lblH + cardPad, pw - cardPad * 2, stackH - cardPad * 2, TRUE);
        } else if (g.rightTab == 3) {
            ShowWindow(g.hInput, SW_HIDE);
            ShowWindow(g.hExpected, SW_HIDE);
            ShowWindow(g.hActual, SW_HIDE);
            ShowWindow(g.hLog, SW_HIDE);
            showDbgCtrls(false);
            showAiCtrls(false);
            showStressCtrls(true);

            int rowH = S(26);
            int lblH = S(19);
            int sy = py;
            MoveWindow(g.hStressStd, px + cardPad, sy + lblH + S(2), pw - cardPad * 2, rowH - S(4), TRUE); sy += lblH + rowH + S(10);
            MoveWindow(g.hStressBrute, px + cardPad, sy + lblH + S(2), pw - cardPad * 2, rowH - S(4), TRUE); sy += lblH + rowH + S(10);
            MoveWindow(g.hStressGen, px + cardPad, sy + lblH + S(2), pw - cardPad * 2, rowH - S(4), TRUE); sy += lblH + rowH + S(14);

            g.buttons.push_back({ BTN_STRESS_TOGGLE, { px, sy, px + pw, sy + S(32) },
                                  g.stressRunning ? L"■ 停止对拍" : L"▶ 开始自动对拍 (100 组)", true });
            sy += S(42);
            MoveWindow(g.hStressLog, px + cardPad, sy + lblH + cardPad, pw - cardPad * 2, std::max(S(70), (H - statusH - S(14)) - (sy + lblH) - cardPad * 2), TRUE);
        } else {
            ShowWindow(g.hInput, SW_HIDE);
            ShowWindow(g.hExpected, SW_HIDE);
            ShowWindow(g.hActual, SW_HIDE);
            ShowWindow(g.hLog, SW_HIDE);
            showDbgCtrls(false);
            showStressCtrls(false);
            showAiCtrls(true);

            int ay = py;
            int bw = (pw - S(12)) / 3;
            g.buttons.push_back({ BTN_AI_DEBUG,  { px, ay, px + bw, ay + S(28) }, L"🔍 查错", false });
            g.buttons.push_back({ BTN_AI_GUIDE,  { px + bw + S(6), ay, px + bw * 2 + S(6), ay + S(28) }, L"💡 思路", false });
            g.buttons.push_back({ BTN_AI_CONFIG, { px + bw * 2 + S(12), ay, px + pw, ay + S(28) }, L"⚙ API", false });
            ay += S(38);

            int sendH = S(32);
            int promptH = S(84);
            int lblH = S(20);
            int bottomY = H - statusH - S(14);
            int sendY = bottomY - sendH;
            int promptY = sendY - S(10) - promptH;
            int outH = std::max(S(70), promptY - lblH - S(10) - (ay + lblH));

            MoveWindow(g.hAiOutput, px + cardPad, ay + lblH + cardPad, pw - cardPad * 2, outH - cardPad * 2, TRUE);
            MoveWindow(g.hAiPrompt, px + cardPad, promptY + cardPad, pw - cardPad * 2, promptH - cardPad * 2, TRUE);
            g.buttons.push_back({ BTN_AI_SEND, { px, sendY, px + pw, sendY + sendH },
                                  g.aiBusy ? L"AI 思考中..." : L"▶ 发送给 AI", true });
        }
    } else {
        ShowWindow(g.hInput, SW_HIDE);
        ShowWindow(g.hExpected, SW_HIDE);
        ShowWindow(g.hActual, SW_HIDE);
        ShowWindow(g.hLog, SW_HIDE);
        ShowWindow(g.hStressStd, SW_HIDE);
        ShowWindow(g.hStressBrute, SW_HIDE);
        ShowWindow(g.hStressGen, SW_HIDE);
        ShowWindow(g.hStressLog, SW_HIDE);
        ShowWindow(g.hAiOutput, SW_HIDE);
        ShowWindow(g.hAiPrompt, SW_HIDE);
        ShowWindow(g.hDbgWatch, SW_HIDE);
        ShowWindow(g.hDbgVars, SW_HIDE);
        ShowWindow(g.hDbgStack, SW_HIDE);
    }

    InvalidateRect(g.hwnd, nullptr, FALSE);
}

// ===================== 双缓冲 GDI+ Fluent 界面绘制 =====================
static void paintMainWindow(HWND hwnd) {
    PAINTSTRUCT ps{};
    HDC hdc = BeginPaint(hwnd, &ps);

    RECT rc{};
    GetClientRect(hwnd, &rc);
    int W = rc.right - rc.left;
    int H = rc.bottom - rc.top;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP hBmp = CreateCompatibleBitmap(hdc, W, H);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, hBmp);

    {
        Gdiplus::Graphics gdip(memDC);
        gdip.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

        auto fillSolid = [&](const RECT& r, COLORREF c) {
            HBRUSH br = CreateSolidBrush(c);
            FillRect(memDC, &r, br);
            DeleteObject(br);
        };

        auto drawLine = [&](int x1, int y1, int x2, int y2, COLORREF c) {
            HPEN pen = CreatePen(PS_SOLID, 1, c);
            HPEN old = (HPEN)SelectObject(memDC, pen);
            MoveToEx(memDC, x1, y1, nullptr);
            LineTo(memDC, x2, y2);
            SelectObject(memDC, old);
            DeleteObject(pen);
        };

        // 1. 背景填充
        fillSolid(g.rcTopBar, g.theme->chrome);
        fillSolid(g.rcStatusBar, g.theme->chrome);
        if (g.rcLeftBar.right > 0) fillSolid(g.rcLeftBar, g.theme->sidebar);
        if (g.rcRightPanel.right > g.rcRightPanel.left) fillSolid(g.rcRightPanel, g.theme->panel);
        fillSolid(g.rcGutter, g.theme->bg);

        // 2. 分割线
        drawLine(0, g.rcTopBar.bottom - 1, W, g.rcTopBar.bottom - 1, g.theme->border);
        drawLine(0, g.rcStatusBar.top, W, g.rcStatusBar.top, g.theme->border);
        if (g.rcLeftBar.right > 0) drawLine(g.rcLeftBar.right - 1, g.rcTopBar.bottom, g.rcLeftBar.right - 1, g.rcStatusBar.top, g.theme->border);
        if (g.rcRightPanel.right > g.rcRightPanel.left) drawLine(g.rcRightPanel.left, g.rcTopBar.bottom, g.rcRightPanel.left, g.rcStatusBar.top, g.theme->border);
        drawLine(g.rcGutter.right - 1, g.rcGutter.top, g.rcGutter.right - 1, g.rcGutter.bottom, g.theme->border);

        SetBkMode(memDC, TRANSPARENT);

        // 2.5 左上角 OIDE 品牌渐变徽章
        {
            RECT logoRc = { S(10), S(10), S(36), S(36) };
            fillGradientRoundedRect(gdip, logoRc, (float)S(7), g.theme->accent, g.theme->accent2);
            SelectObject(memDC, g.hUiBoldFont);
            SetTextColor(memDC, g.theme->accentText);
            DrawTextW(memDC, L"O", -1, &logoRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        // 3. 顶部当前文件名胶囊显示
        if (!g.currentFile.empty()) {
            std::wstring fn = g.currentFile.filename().wstring() + (g.dirty ? L" ●" : L"");
            RECT fnRc = { S(334), S(9), W - S(620), S(39) };
            if (fnRc.right > fnRc.left + S(70)) {
                SelectObject(memDC, g.hUiBoldFont);
                RECT measure = { 0, 0, fnRc.right - fnRc.left - S(20), S(30) };
                DrawTextW(memDC, fn.c_str(), -1, &measure, DT_CALCRECT | DT_SINGLELINE);
                int pillW = std::min((int)(fnRc.right - fnRc.left), (int)(measure.right + S(22)));
                RECT pill = { fnRc.left, fnRc.top, fnRc.left + pillW, fnRc.bottom };
                fillRoundedRect(gdip, pill, (float)S(14), g.theme->surface, g.theme->border);
                SetTextColor(memDC, g.theme->text);
                DrawTextW(memDC, fn.c_str(), -1, &pill, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
        }

        // 3.5 右侧分段胶囊轨道 & 滑动高亮胶囊
        if (g.rcRightPanel.right - g.rcRightPanel.left >= S(260)) {
            fillRoundedRect(gdip, g.rcRTabTrack, (float)S(8), g.theme->track, g.theme->border);
            if (g.animRTabX >= 0.0f && g.animRTabW > 4.0f) {
                RECT slideRc = { (LONG)g.animRTabX, g.rcRTabTrack.top + S(2), (LONG)(g.animRTabX + g.animRTabW), g.rcRTabTrack.bottom - S(2) };
                fillRoundedRect(gdip, slideRc, (float)S(6), g.theme->surface, g.theme->border);
            }
            if (g.rightTab == 0) {
                fillRoundedRect(gdip, g.rcSlotTrack, (float)S(7), g.theme->track, g.theme->border);
                if (g.animSlotX >= 0.0f && g.animSlotW > 4.0f) {
                    RECT slotSlide = { (LONG)g.animSlotX, g.rcSlotTrack.top + S(2), (LONG)(g.animSlotX + g.animSlotW), g.rcSlotTrack.bottom - S(2) };
                    fillRoundedRect(gdip, slotSlide, (float)S(5), g.theme->surface, g.theme->border);
                }
            }
        }

        // 4. 绘制所有 Fluent 圆角按钮（带 60fps 悬停渐变插值 + 渐变主按钮）
        for (const auto& b : g.buttons) {
            bool isSegTab = (b.id == BTN_RTAB_CASES || b.id == BTN_RTAB_LOG || b.id == BTN_RTAB_DEBUG ||
                             b.id == BTN_RTAB_STRESS || b.id == BTN_RTAB_AI ||
                             b.id == BTN_SAMPLE_1 || b.id == BTN_SAMPLE_2 || b.id == BTN_SAMPLE_3);
            float ht = ((int)b.id < 48) ? g.btnHoverT[(int)b.id] : 0.0f;

            if (!isSegTab) {
                if (b.accent) {
                    COLORREF c1 = lerpColor(g.theme->accent, g.theme->accentHover, ht);
                    COLORREF c2 = lerpColor(g.theme->accent2, g.theme->accentHover, ht);
                    fillGradientRoundedRect(gdip, b.rc, (float)S(7), c1, c2);
                } else {
                    COLORREF baseBg = b.active ? g.theme->active : g.theme->surface;
                    COLORREF bg = lerpColor(baseBg, g.theme->hover, ht * (b.active ? 0.35f : 1.0f));
                    COLORREF bd = lerpColor(b.active ? g.theme->accent : g.theme->border, g.theme->accent, ht * 0.55f);
                    fillRoundedRect(gdip, b.rc, (float)S(7), bg, bd);
                }
            } else if (!b.active && ht > 0.02f) {
                fillRoundedRect(gdip, b.rc, (float)S(6), g.theme->hover, CLR_INVALID, (BYTE)(ht * 160));
            }

            SelectObject(memDC, (b.accent || b.active) ? g.hUiBoldFont : g.hUiFont);
            SetTextColor(memDC, b.accent ? g.theme->accentText : (b.active ? g.theme->accent : g.theme->text));
            RECT tr = b.rc;
            DrawTextW(memDC, b.text.c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        // 4.5 顶栏底部流光扫描进度条（编译/运行/对拍/AI 思考期间显示）
        if (g.busy || g.stressRunning || g.aiBusy) {
            int barW = std::max(S(140), W / 4);
            int barX = (int)(g.shimmerPhase * W) - barW / 2;
            RECT glowRc = { std::max(0, barX), g.rcTopBar.bottom - S(3), std::min(W, barX + barW), g.rcTopBar.bottom };
            if (glowRc.right > glowRc.left) {
                fillGradientRoundedRect(gdip, glowRc, 1.5f, g.theme->accent, g.theme->accent2);
            }
        }

        // 5. 左侧极简文件列表（平滑滑动宽度 + 丝滑蓝条指示器）
        if (g.rcLeftBar.right >= S(80)) {
            RECT hdr = { g.rcLeftBar.left + S(14), g.rcLeftBar.top + S(10), g.rcLeftBar.right - S(42), g.rcLeftBar.top + S(32) };
            SelectObject(memDC, g.hUiBoldFont);
            SetTextColor(memDC, g.theme->muted);
            DrawTextW(memDC, L"题目工作区", -1, &hdr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            RECT cntRc = { g.rcLeftBar.right - S(36), g.rcLeftBar.top + S(12), g.rcLeftBar.right - S(12), g.rcLeftBar.top + S(30) };
            fillRoundedRect(gdip, cntRc, (float)S(9), g.theme->track);
            SelectObject(memDC, g.hUiFont);
            DrawTextW(memDC, std::to_wstring(g.fileList.size()).c_str(), -1, &cntRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            int itemY = g.rcLeftBar.top + S(40);
            int itemH = S(30);
            for (size_t idx = 0; idx < g.fileList.size(); ++idx) {
                if (itemY + itemH > g.rcLeftBar.bottom) break;
                RECT itemRc = { g.rcLeftBar.left + S(8), itemY, g.rcLeftBar.right - S(8), itemY + itemH };
                bool isCur = (g.fileList[idx] == g.currentFile);
                bool isHov = ((int)idx == g.hoverFileIdx);
                if (isCur || isHov) {
                    fillRoundedRect(gdip, itemRc, (float)S(7), isCur ? g.theme->active : g.theme->hover);
                }
                RECT txtRc = { itemRc.left + S(14), itemRc.top, itemRc.right - S(8), itemRc.bottom };
                SelectObject(memDC, isCur ? g.hUiBoldFont : g.hUiFont);
                SetTextColor(memDC, isCur ? g.theme->text : g.theme->muted);
                std::wstring name = g.fileList[idx].filename().wstring();
                DrawTextW(memDC, name.c_str(), -1, &txtRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                itemY += itemH + S(2);
            }
            if (g.animFilePillY >= (float)g.rcLeftBar.top && !g.currentFile.empty()) {
                int py = (int)std::round(g.animFilePillY);
                if (py + S(24) < g.rcLeftBar.bottom) {
                    RECT bar = { g.rcLeftBar.left + S(10), py + S(6), g.rcLeftBar.left + S(13), py + S(24) };
                    fillGradientRoundedRect(gdip, bar, 2.0f, g.theme->accent, g.theme->accent2);
                }
            }
        }

        // 6. 编辑器左侧行号列（支持断点红点 ● + 调试执行行箭头 ▶ + 编译错误红标 ✗）
        if (g.hEditor) {
            int firstLine = (int)SendMessageW(g.hEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
            int totalLines = (int)SendMessageW(g.hEditor, EM_GETLINECOUNT, 0, 0);
            SelectObject(memDC, g.hCodeFont);
            for (int l = firstLine; l < totalLines; ++l) {
                int lineNum = l + 1;
                int charIdx = (int)SendMessageW(g.hEditor, EM_LINEINDEX, l, 0);
                POINTL pt{};
                SendMessageW(g.hEditor, EM_POSFROMCHAR, (WPARAM)&pt, charIdx);
                int y = g.rcEditor.top + pt.y;
                if (y > g.rcGutter.bottom) break;
                if (y + S(20) < g.rcGutter.top) continue;

                // 当前调试暂停行浅黄高亮底条
                if (g.debugCurrentLine == lineNum) {
                    RECT hl = { g.rcGutter.left + S(2), y, g.rcGutter.right - S(2), y + S(20) };
                    fillRoundedRect(gdip, hl, (float)S(4), g.debugCrashed ? g.theme->waBg : g.theme->warnBg);
                } else if (g.errorLine == lineNum) {
                    RECT hl = { g.rcGutter.left + S(2), y, g.rcGutter.right - S(2), y + S(20) };
                    fillRoundedRect(gdip, hl, (float)S(4), g.theme->waBg);
                }

                // 断点红点 ●
                if (g.breakpoints.count(lineNum)) {
                    Gdiplus::SolidBrush bpBr(Gdiplus::Color(255, 229, 57, 53));
                    gdip.FillEllipse(&bpBr, (float)(g.rcGutter.left + S(5)), (float)(y + S(5)), (float)S(9), (float)S(9));
                }
                // 调试执行箭头 ▶
                if (g.debugCurrentLine == lineNum) {
                    Gdiplus::SolidBrush arrBr(toGdipColor(g.debugCrashed ? g.theme->waFg : RGB(245, 158, 11)));
                    Gdiplus::PointF pts[3] = {
                        { (float)(g.rcGutter.left + S(6)),  (float)(y + S(4)) },
                        { (float)(g.rcGutter.left + S(14)), (float)(y + S(9)) },
                        { (float)(g.rcGutter.left + S(6)),  (float)(y + S(14)) }
                    };
                    gdip.FillPolygon(&arrBr, pts, 3);
                }

                bool isCurLine = (lineNum == g.cursorLine);
                SetTextColor(memDC, (g.errorLine == lineNum) ? g.theme->waFg : (isCurLine ? g.theme->text : g.theme->gutterText));
                RECT lr = { g.rcGutter.left + S(14), y, g.rcGutter.right - S(7), y + S(20) };
                std::wstring num = std::to_wstring(lineNum);
                DrawTextW(memDC, num.c_str(), -1, &lr, DT_RIGHT | DT_TOP | DT_SINGLELINE);
            }
        }

        // 7. 右侧评测结果卡片与圆角输入框卡片
        if (g.rcRightPanel.right - g.rcRightPanel.left >= S(260)) {
            if (g.rightTab != 4) {
                COLORREF vBg = g.theme->surface;
                COLORREF vFg = g.theme->text;
                std::wstring vText = (g.rightTab == 2) ? g.debugStatus : g.statusText;
                if (g.rightTab == 2) {
                    if (g.debugCrashed) { vBg = g.theme->waBg; vFg = g.theme->waFg; }
                    else if (g.gdb.isRunning()) { vBg = g.theme->warnBg; vFg = g.theme->warnFg; }
                } else if (g.verdictStatus == L"AC") {
                    vBg = g.theme->acBg; vFg = g.theme->acFg;
                    vText = L"✓ AC 通过  ·  编译 " + std::to_wstring(g.lastCompileMs) + L"ms / 运行 " + std::to_wstring(g.lastRunMs) + L"ms";
                } else if (g.verdictStatus == L"WA") {
                    vBg = g.theme->waBg; vFg = g.theme->waFg;
                    vText = L"✗ WA 答案错误  ·  运行 " + std::to_wstring(g.lastRunMs) + L"ms";
                } else if (g.verdictStatus == L"TLE") {
                    vBg = g.theme->warnBg; vFg = g.theme->warnFg;
                    vText = L"⏱ TLE 超时  ·  > 1500ms";
                } else if (g.verdictStatus == L"RE") {
                    vBg = g.theme->waBg; vFg = g.theme->waFg;
                    vText = L"✗ RE 运行错误";
                } else if (g.verdictStatus == L"CE") {
                    vBg = g.theme->waBg; vFg = g.theme->waFg;
                    vText = L"✗ CE 编译失败（请看编译日志）";
                }

                COLORREF pulseBg = lerpColor(vBg, vFg, g.verdictPulse * 0.22f);
                COLORREF pulseBd = lerpColor(g.theme->border, vFg, g.verdictPulse * 0.7f);
                fillRoundedRect(gdip, g.rcVerdict, (float)S(8), pulseBg, pulseBd);
                SelectObject(memDC, g.hUiBoldFont);
                SetTextColor(memDC, vFg);
                RECT vr = { g.rcVerdict.left + S(12), g.rcVerdict.top, g.rcVerdict.right - S(12), g.rcVerdict.bottom };
                DrawTextW(memDC, vText.c_str(), -1, &vr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }

            auto drawBoxLabel = [&](HWND hEdit, const wchar_t* label) {
                RECT er{};
                GetWindowRect(hEdit, &er);
                MapWindowPoints(HWND_DESKTOP, hwnd, (LPPOINT)&er, 2);
                int pad = S(5);
                RECT cardRc = { er.left - pad, er.top - pad, er.right + pad, er.bottom + pad };
                if (label && label[0]) {
                    RECT lr = { cardRc.left + S(2), cardRc.top - S(19), cardRc.right, cardRc.top - S(2) };
                    SelectObject(memDC, g.hUiFont);
                    SetTextColor(memDC, g.theme->muted);
                    DrawTextW(memDC, label, -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                }
                fillRoundedRect(gdip, cardRc, (float)S(8), g.theme->surface, g.theme->border);
            };

            if (g.rightTab == 0) {
                drawBoxLabel(g.hInput, L"样例输入 (stdin)");
                drawBoxLabel(g.hExpected, L"期望输出 (留空则仅运行查看输出)");
                drawBoxLabel(g.hActual, L"实际输出 (stdout)");
            } else if (g.rightTab == 1) {
                drawBoxLabel(g.hLog, nullptr);
            } else if (g.rightTab == 2) {
                drawBoxLabel(g.hDbgWatch, nullptr);
                drawBoxLabel(g.hDbgVars, L"变量与监视 (如输入 a[0]@5 查看数组)");
                drawBoxLabel(g.hDbgStack, L"调用栈 & 实时输出 (自动喂入当前样例)");
            } else if (g.rightTab == 3) {
                drawBoxLabel(g.hStressStd, L"正解程序 (std)");
                drawBoxLabel(g.hStressBrute, L"暴力程序 (brute)");
                drawBoxLabel(g.hStressGen, L"数据生成器 (gen)");
                drawBoxLabel(g.hStressLog, L"对拍结果 / Hack 详情");
            } else {
                std::wstring aiHdr = L"AI 教练回复 (" + g.aiConfig.model + L")";
                drawBoxLabel(g.hAiOutput, aiHdr.c_str());
                drawBoxLabel(g.hAiPrompt, L"粘贴题目描述或输入问题 (Ctrl+Enter 发送)");
            }
        }

        // 8. 底部极简状态栏
        {
            Gdiplus::SolidBrush dotBrush(toGdipColor(g.compiler.found ? RGB(34, 197, 94) : RGB(239, 68, 68)));
            gdip.FillEllipse(&dotBrush, (float)S(12), (float)(g.rcStatusBar.top + S(9)), (float)S(8), (float)S(8));

            SelectObject(memDC, g.hUiFont);
            SetTextColor(memDC, g.theme->muted);
            std::wstring leftInfo = g.compiler.version + L"   |   " + PRESETS[g.presetIdx].flags;
            if (g.timerMode == 1) leftInfo += L"   |   ⏱ " + formatTimerClock(g.timerSeconds);
            else if (g.timerMode == 2 || g.timerMode == 3) leftInfo += L"   |   ⏱ 剩余 " + formatTimerClock(g.timerSeconds);
            if (g.hasFreopen) leftInfo += L"   |   ⚠ 含 freopen";
            SetTextColor(memDC, g.hasFreopen ? g.theme->warnFg : (g.timerMode > 0 ? g.theme->accent : g.theme->muted));
            RECT lrc = { S(26), g.rcStatusBar.top, W - S(360), g.rcStatusBar.bottom };
            DrawTextW(memDC, leftInfo.c_str(), -1, &lrc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            SetTextColor(memDC, g.theme->muted);

            std::wstring rightInfo = g.codeFontName + L" " + std::to_wstring(g.fontPt / 10) + L"." + std::to_wstring(g.fontPt % 10) +
                                     L"pt   |   行 " + std::to_wstring(g.cursorLine) + L", 列 " + std::to_wstring(g.cursorCol) +
                                     L"   |   UTF-8   |   F9 编译 · F10 控制台 · F11 评测";
            RECT rrc = { S(26), g.rcStatusBar.top, W - S(12), g.rcStatusBar.bottom };
            DrawTextW(memDC, rightInfo.c_str(), -1, &rrc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
    }

    BitBlt(hdc, 0, 0, W, H, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(hBmp);
    DeleteDC(memDC);
    EndPaint(hwnd, &ps);
}

// ===================== 编辑器子类化：Tab 4 空格 + 回车自动缩进 + 行号同步 =====================
static LRESULT CALLBACK EditorSubProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_KEYDOWN) {
        if (wParam == VK_TAB) {
            SendMessageW(hwnd, EM_REPLACESEL, TRUE, (LPARAM)L"    ");
            return 0;
        }
        if (wParam == VK_RETURN) {
            CHARRANGE cr{};
            SendMessageW(hwnd, EM_EXGETSEL, 0, (LPARAM)&cr);
            int lineIdx = (int)SendMessageW(hwnd, EM_EXLINEFROMCHAR, 0, cr.cpMin);
            wchar_t lineBuf[1024]{};
            *(WORD*)lineBuf = 1020;
            int len = (int)SendMessageW(hwnd, EM_GETLINE, lineIdx, (LPARAM)lineBuf);
            lineBuf[len] = L'\0';
            std::wstring indent = L"\r\n";
            for (int i = 0; i < len && (lineBuf[i] == L' ' || lineBuf[i] == L'\t'); ++i) {
                indent.push_back(lineBuf[i]);
            }
            // 如果当前行以 '{' 结尾，额外缩进 4 空格
            int t = len - 1;
            while (t >= 0 && (lineBuf[t] == L' ' || lineBuf[t] == L'\t' || lineBuf[t] == L'\r' || lineBuf[t] == L'\n')) --t;
            if (t >= 0 && lineBuf[t] == L'{') indent += L"    ";
            SendMessageW(hwnd, EM_REPLACESEL, TRUE, (LPARAM)indent.c_str());
            return 0;
        }
    }
    if (msg == WM_CHAR) {
        wchar_t ch = (wchar_t)wParam;
        const wchar_t* pairStr = nullptr;
        if (ch == L'(') pairStr = L"()";
        else if (ch == L'[') pairStr = L"[]";
        else if (ch == L'{') pairStr = L"{}";
        else if (ch == L'"') pairStr = L"\"\"";
        else if (ch == L'\'') pairStr = L"''";
        if (pairStr) {
            CHARRANGE cr{};
            SendMessageW(hwnd, EM_EXGETSEL, 0, (LPARAM)&cr);
            if (cr.cpMin == cr.cpMax) {
                SendMessageW(hwnd, EM_REPLACESEL, TRUE, (LPARAM)pairStr);
                CHARRANGE mid{ cr.cpMin + 1, cr.cpMin + 1 };
                SendMessageW(hwnd, EM_EXSETSEL, 0, (LPARAM)&mid);
                updateCursorStatus();
                return 0;
            }
        }
    }
    LRESULT r = CallWindowProcW(g.origEditorProc, hwnd, msg, wParam, lParam);
    if (msg == WM_VSCROLL || msg == WM_MOUSEWHEEL || msg == WM_KEYUP || msg == WM_LBUTTONUP) {
        updateCursorStatus();
    }
    return r;
}

// ===================== 主窗口消息处理 =====================
static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            g.hwnd = hwnd;
            {
                using GetDpiFn = UINT (WINAPI *)(HWND);
                auto fn = (GetDpiFn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
                g.dpi = fn ? (int)fn(hwnd) : 96;
            }
            LoadLibraryW(L"Msftedit.dll");

            g.hEditor = CreateWindowExW(
                0, MSFTEDIT_CLASS, L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_NOHIDESEL | ES_WANTRETURN,
                0, 0, 100, 100, hwnd, (HMENU)(INT_PTR)IDC_EDITOR, GetModuleHandleW(nullptr), nullptr
            );
            SendMessageW(g.hEditor, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SELCHANGE | ENM_SCROLL);
            SendMessageW(g.hEditor, EM_EXLIMITTEXT, 0, 4 * 1024 * 1024);
            g.origEditorProc = (WNDPROC)SetWindowLongPtrW(g.hEditor, GWLP_WNDPROC, (LONG_PTR)EditorSubProc);

            auto makeEdit = [&](int id, bool readOnly) {
                DWORD style = WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN;
                if (readOnly) style |= ES_READONLY;
                return CreateWindowExW(0, L"EDIT", L"", style, 0, 0, 100, 100, hwnd, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
            };
            g.hInput = makeEdit(IDC_INPUT, false);
            g.hExpected = makeEdit(IDC_EXPECTED, false);
            g.hActual = makeEdit(IDC_ACTUAL, true);
            g.hLog = makeEdit(IDC_LOG, true);

            auto makeSingleEdit = [&](int id, const wchar_t* defText) {
                return CreateWindowExW(0, L"EDIT", defText, WS_CHILD | ES_AUTOHSCROLL,
                                       0, 0, 100, 24, hwnd, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
            };
            g.hStressStd = makeSingleEdit(IDC_STRESS_STD, L"");
            g.hStressBrute = makeSingleEdit(IDC_STRESS_BRUTE, L"brute.cpp");
            g.hStressGen = makeSingleEdit(IDC_STRESS_GEN, L"gen.cpp");
            g.hStressLog = makeEdit(IDC_STRESS_LOG, true);
            ShowWindow(g.hStressLog, SW_HIDE);
            SetWindowTextW(g.hStressLog, L"使用说明：\r\n1. 在工作区准备好正解、暴力 (brute.cpp) 和生成器 (gen.cpp，可点顶部「模板」快速生成)。\r\n2. 点击上方「开始自动对拍」，拍出 WA 会自动将 Hack 数据载入样例框。");

            g.hAiOutput = makeEdit(IDC_AI_OUTPUT, true);
            g.hAiPrompt = makeEdit(IDC_AI_PROMPT, false);
            ShowWindow(g.hAiOutput, SW_HIDE);
            ShowWindow(g.hAiPrompt, SW_HIDE);
            SetWindowTextW(g.hAiOutput, L"欢迎使用 OIDE 原生 AI 教练！\r\n\r\n1. 首次使用请点击上方「⚙ API」填入你的 DeepSeek（或任意 OpenAI 兼容）API Key。\r\n2. 点「🔍 查错」：自动分析当前代码 + 编译报错 + 样例 WA 原因。\r\n3. 在下方粘贴题目描述后点「💡 思路」：AI 教练带你逐步理清算法与复杂度。");

            g.hDbgWatch = makeSingleEdit(IDC_DBG_WATCH, L"");
            g.hDbgVars = makeEdit(IDC_DBG_VARS, true);
            g.hDbgStack = makeEdit(IDC_DBG_STACK, true);
            ShowWindow(g.hDbgWatch, SW_HIDE);
            ShowWindow(g.hDbgVars, SW_HIDE);
            ShowWindow(g.hDbgStack, SW_HIDE);
            SetWindowTextW(g.hDbgVars, L"调试使用指南：\r\n1. 点击代码左侧行号列（或按 F2）即可添加/取消红色断点 ●。\r\n2. 按 F5 启动调试：自动用 -g -O0 -DLOCAL 编译，并自动喂入当前样例作为输入！\r\n3. 暂停后可按 F8 单步跳过、F7 步入函数、Shift+F8 跳出、F5 继续。\r\n4. 上方输入框可监视任意 C++ 表达式或数组切片（如 a[1]@5）。");
            SetWindowTextW(g.hDbgStack, L"等待启动调试...");

            recreateResources();
            layoutAll();

            // 探测工作区与 MinGW 编译器
            wchar_t exeBuf[MAX_PATH];
            GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
            g.exeDir = fs::path(exeBuf).parent_path();
            g.aiConfig = loadAiConfig(g.exeDir);
            g.workspaceDir = g.exeDir / L"workspace";
            std::error_code ec;
            fs::create_directories(g.workspaceDir, ec);
            g.compiler = detectMinGW(g.exeDir);
            g.gdbPath = detectGdb(g.exeDir, g.compiler);

            refreshFileList();
            if (g.fileList.empty()) {
                fs::path starter = g.workspaceDir / L"P1001_A+B.cpp";
                writeFileUtf8(starter,
                    "#include <bits/stdc++.h>\nusing namespace std;\n\n// 洛谷 P1001 A+B Problem\nint main() {\n    ios::sync_with_stdio(false);\n    cin.tie(nullptr);\n\n    long long a, b;\n    if (cin >> a >> b) {\n        cout << a + b << '\\n';\n    }\n    return 0;\n}\n");
                writeFileUtf8(g.workspaceDir / L".oide-cases" / L"P1001_A+B.cpp.in", "20 30\n");
                writeFileUtf8(g.workspaceDir / L".oide-cases" / L"P1001_A+B.cpp.ans", "50\n");
                refreshFileList();
            }
            if (!g.fileList.empty()) openFile(g.fileList[0]);
            SetFocus(g.hEditor);
            return 0;
        }

        case WM_SIZE:
            g.animRTabX = -1.0f;
            g.animSlotX = -1.0f;
            layoutAll();
            startAnim();
            return 0;

        case WM_DPICHANGED: {
            g.dpi = HIWORD(wParam);
            recreateResources();
            RECT* suggested = (RECT*)lParam;
            SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                         suggested->right - suggested->left, suggested->bottom - suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            layoutAll();
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
            paintMainWindow(hwnd);
            return 0;

        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC: {
            HDC hdc = (HDC)wParam;
            SetTextColor(hdc, g.theme->text);
            SetBkColor(hdc, g.theme->surface);
            return (LRESULT)g.hBrushSurface;
        }

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);
            if (id == IDC_EDITOR && code == EN_CHANGE && !g.highlighting) {
                g.dirty = true;
                recordUndoSnapshot(false);
                KillTimer(hwnd, TIMER_HIGHLIGHT);
                SetTimer(hwnd, TIMER_HIGHLIGHT, 180, nullptr);
                InvalidateRect(hwnd, &g.rcTopBar, FALSE);
                InvalidateRect(hwnd, &g.rcGutter, FALSE);
            }
            return 0;
        }

        case WM_TIMER:
            if (wParam == TIMER_HIGHLIGHT) {
                KillTimer(hwnd, TIMER_HIGHLIGHT);
                applyCppSyntaxHighlight();
                checkFreopenWarning();
            } else if (wParam == TIMER_CONTEST) {
                if (g.timerMode == 1) {
                    g.timerSeconds++;
                } else if (g.timerMode == 2 || g.timerMode == 3) {
                    if (g.timerSeconds > 0) g.timerSeconds--;
                    if (g.timerSeconds == 0) {
                        KillTimer(hwnd, TIMER_CONTEST);
                        g.statusText = L"⏱ 倒计时结束！";
                        MessageBeep(MB_ICONINFORMATION);
                    }
                }
                InvalidateRect(hwnd, &g.rcStatusBar, FALSE);
            } else if (wParam == TIMER_ANIM) {
                stepAnimations();
            }
            return 0;

        case WM_MOUSEMOVE: {
            POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            ButtonId nextBtn = BTN_NONE;
            for (const auto& b : g.buttons) {
                if (PtInRect(&b.rc, pt)) { nextBtn = b.id; break; }
            }
            int nextFile = -1;
            if (g.showLeft && PtInRect(&g.rcLeftBar, pt)) {
                int y = pt.y - (g.rcLeftBar.top + S(38));
                int step = S(32);
                if (y >= 0) {
                    int idx = y / step;
                    if (idx >= 0 && idx < (int)g.fileList.size()) nextFile = idx;
                }
            }
            if (nextBtn != g.hoverBtn || nextFile != g.hoverFileIdx) {
                g.hoverBtn = nextBtn;
                g.hoverFileIdx = nextFile;
                startAnim();
            }
            bool onGutter = PtInRect(&g.rcGutter, pt);
            SetCursor(LoadCursorW(nullptr, (nextBtn != BTN_NONE || nextFile != -1 || onGutter) ? IDC_HAND : IDC_ARROW));
            return 0;
        }

        case WM_LBUTTONDOWN: {
            POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            for (const auto& b : g.buttons) {
                if (PtInRect(&b.rc, pt)) {
                    switch (b.id) {
                        case BTN_SIDEBAR: g.showLeft = !g.showLeft; startAnim(); break;
                        case BTN_RIGHT: g.showRight = !g.showRight; startAnim(); break;
                        case BTN_NEW: createNewCppFile(); startAnim(); break;
                        case BTN_OPEN: openFileDialog(); startAnim(); break;
                        case BTN_SAVE: saveCurrentFile(); break;
                        case BTN_SNIPPET: showSnippetMenu(); break;
                        case BTN_PRESET:
                            g.presetIdx = (g.presetIdx + 1) % PRESET_COUNT;
                            layoutAll();
                            break;
                        case BTN_COMPILE: triggerAction(0); startAnim(); break;
                        case BTN_CONSOLE: triggerAction(2); startAnim(); break;
                        case BTN_DEBUG: triggerStartOrContinueDebug(); break;
                        case BTN_RUN: triggerAction(1); startAnim(); break;
                        case BTN_THEME:
                            g.theme = g.theme->isDark ? &THEME_LIGHT : &THEME_DARK;
                            recreateResources();
                            applyCppSyntaxHighlight();
                            layoutAll();
                            break;
                        case BTN_ZEN:
                            g.zenMode = !g.zenMode;
                            g.showLeft = !g.zenMode;
                            g.showRight = !g.zenMode;
                            startAnim();
                            break;
                        case BTN_RTAB_CASES:
                            g.rightTab = 0;
                            layoutAll();
                            startAnim();
                            break;
                        case BTN_RTAB_LOG:
                            g.rightTab = 1;
                            layoutAll();
                            startAnim();
                            break;
                        case BTN_RTAB_DEBUG:
                            g.rightTab = 2;
                            layoutAll();
                            startAnim();
                            break;
                        case BTN_RTAB_STRESS:
                            g.rightTab = 3;
                            layoutAll();
                            startAnim();
                            break;
                        case BTN_RTAB_AI:
                            g.rightTab = 4;
                            layoutAll();
                            startAnim();
                            break;
                        case BTN_DBG_START:
                            triggerStartOrContinueDebug();
                            break;
                        case BTN_DBG_NEXT:
                            g.gdb.stepOver();
                            break;
                        case BTN_DBG_STEP:
                            g.gdb.stepInto();
                            break;
                        case BTN_DBG_OUT:
                            g.gdb.stepOut();
                            break;
                        case BTN_DBG_STOP:
                            stopDebugSession();
                            break;
                        case BTN_DBG_ADD_WATCH:
                            addWatchExpression();
                            break;
                        case BTN_DBG_CLR_WATCH:
                            clearWatchExpressions();
                            break;
                        case BTN_STRESS_TOGGLE:
                            toggleStressTest();
                            startAnim();
                            break;
                        case BTN_AI_DEBUG:
                            triggerAiRequest(0);
                            startAnim();
                            break;
                        case BTN_AI_GUIDE:
                            triggerAiRequest(1);
                            startAnim();
                            break;
                        case BTN_AI_CONFIG:
                            showAiConfigDialog();
                            break;
                        case BTN_AI_SEND:
                            triggerAiRequest(2);
                            startAnim();
                            break;
                        case BTN_SAMPLE_1:
                            switchSampleSlot(0);
                            startAnim();
                            break;
                        case BTN_SAMPLE_2:
                            switchSampleSlot(1);
                            startAnim();
                            break;
                        case BTN_SAMPLE_3:
                            switchSampleSlot(2);
                            startAnim();
                            break;
                        case BTN_SAMPLE_CLEAR:
                            clearCurrentSample();
                            break;
                        default: break;
                    }
                    return 0;
                }
            }
            if (g.showLeft && PtInRect(&g.rcLeftBar, pt)) {
                int y = pt.y - (g.rcLeftBar.top + S(40));
                int idx = y / S(32);
                if (y >= 0 && idx >= 0 && idx < (int)g.fileList.size()) {
                    openFile(g.fileList[idx]);
                    startAnim();
                }
            } else if (PtInRect(&g.rcGutter, pt) && g.hEditor) {
                // 点击行号槽切换断点
                int firstLine = (int)SendMessageW(g.hEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
                int totalLines = (int)SendMessageW(g.hEditor, EM_GETLINECOUNT, 0, 0);
                int clickedLine = -1;
                for (int l = firstLine; l < totalLines; ++l) {
                    int charIdx = (int)SendMessageW(g.hEditor, EM_LINEINDEX, l, 0);
                    POINTL lp{};
                    SendMessageW(g.hEditor, EM_POSFROMCHAR, (WPARAM)&lp, charIdx);
                    int ly = g.rcEditor.top + lp.y;
                    if (pt.y >= ly && pt.y < ly + S(24)) {
                        clickedLine = l + 1;
                        break;
                    }
                    if (ly > pt.y) break;
                }
                if (clickedLine > 0) toggleBreakpointAtLine(clickedLine);
            }
            return 0;
        }

        case WM_RBUTTONUP: {
            POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            if (!g.showLeft || !PtInRect(&g.rcLeftBar, pt)) return 0;

            int y = pt.y - (g.rcLeftBar.top + S(38));
            int idx = (y >= 0) ? (y / S(32)) : -1;
            bool onFile = (idx >= 0 && idx < (int)g.fileList.size());

            HMENU hMenu = CreatePopupMenu();
            if (onFile) {
                AppendMenuW(hMenu, MF_STRING, IDM_FILE_OPEN, L"打开文件");
                AppendMenuW(hMenu, MF_STRING, IDM_FILE_RENAME, L"重命名...");
                AppendMenuW(hMenu, MF_STRING, IDM_FILE_DUPLICATE, L"复制一份");
                AppendMenuW(hMenu, MF_STRING, IDM_FILE_EXPLORER, L"在资源管理器中显示");
                AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(hMenu, MF_STRING, IDM_FILE_DELETE, L"删除文件");
            } else {
                AppendMenuW(hMenu, MF_STRING, IDM_WS_NEW, L"新建空白 .cpp 文件");
                AppendMenuW(hMenu, MF_STRING, IDM_WS_EXPLORER, L"在资源管理器中打开工作区");
                AppendMenuW(hMenu, MF_STRING, IDM_WS_REFRESH, L"刷新文件列表");
            }

            POINT screenPt = pt;
            ClientToScreen(hwnd, &screenPt);
            SetForegroundWindow(hwnd);
            int cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screenPt.x, screenPt.y, 0, hwnd, nullptr);
            DestroyMenu(hMenu);

            if (onFile) {
                fs::path target = g.fileList[idx];
                if (cmd == IDM_FILE_OPEN) openFile(target);
                else if (cmd == IDM_FILE_RENAME) renameWorkspaceFile(target);
                else if (cmd == IDM_FILE_DUPLICATE) duplicateWorkspaceFile(target);
                else if (cmd == IDM_FILE_EXPLORER) revealInExplorer(target);
                else if (cmd == IDM_FILE_DELETE) deleteWorkspaceFile(target);
            } else {
                if (cmd == IDM_WS_NEW) createNewCppFile();
                else if (cmd == IDM_WS_EXPLORER) ShellExecuteW(nullptr, L"open", g.workspaceDir.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                else if (cmd == IDM_WS_REFRESH) { refreshFileList(); InvalidateRect(hwnd, &g.rcLeftBar, FALSE); }
            }
            return 0;
        }

        case WM_APP_RUN_DONE: {
            int mode = (int)wParam;
            auto* v = (RunVerdict*)lParam;
            g.busy = false;
            g.lastCompileMs = v->compileMs;
            g.lastRunMs = v->runMs;
            g.verdictStatus = v->status;
            g.verdictPulse = 1.0f;
            startAnim();

            SetWindowTextW(g.hLog, v->compileLog.c_str());
            if (mode == 3) {
                if (v->compiled) {
                    g.rightTab = 2;
                    g.showRight = true;
                    g.debugStatus = L"GDB 已启动，正在运行至断点...";
                    bool ok = g.gdb.start(
                        hwnd, g.gdbPath, v->exePath, g.currentFile, g.workspaceDir,
                        g.breakpoints, wideToUtf8(getWindowTextWStr(g.hInput)), g.watchExprs
                    );
                    if (!ok) {
                        g.debugStatus = L"启动 gdb.exe 失败";
                        SetWindowTextW(g.hDbgVars, g.debugStatus.c_str());
                    }
                } else {
                    g.errorLine = v->firstErrorLine;
                    if (v->firstErrorLine > 0) jumpEditorToLine(v->firstErrorLine);
                    g.rightTab = 1;
                    g.showRight = true;
                    g.debugStatus = L"Debug 编译失败，请先修复编译错误";
                    g.statusText = g.debugStatus;
                }
            } else if (mode == 1 && v->compiled) {
                SetWindowTextW(g.hActual, v->actual.c_str());
                g.rightTab = 0;
                g.statusText = L"评测完成：" + v->status;
            } else if (!v->compiled) {
                g.errorLine = v->firstErrorLine;
                if (v->firstErrorLine > 0) jumpEditorToLine(v->firstErrorLine);
                g.rightTab = 1;
                g.showRight = true;
                g.statusText = (v->firstErrorLine > 0)
                    ? (L"编译失败 · 第 " + std::to_wstring(v->firstErrorLine) + L" 行")
                    : L"编译失败，请查看右侧编译日志";
            } else if (mode == 0) {
                g.statusText = L"编译成功 (" + std::to_wstring(v->compileMs) + L" ms)";
            } else if (mode == 2) {
                g.statusText = L"已在独立控制台窗口运行 (F10)";
            }
            delete v;
            layoutAll();
            return 0;
        }

        case WM_APP_DEBUG_UPDATE: {
            auto* snap = (DebugSnapshot*)lParam;
            g.debugCurrentLine = snap->currentLine;
            g.debugCrashed = snap->crashed;
            g.debugStatus = snap->statusMsg;
            g.statusText = snap->statusMsg;
            if (!snap->varsText.empty()) SetWindowTextW(g.hDbgVars, snap->varsText.c_str());
            if (!snap->stackAndOutText.empty()) SetWindowTextW(g.hDbgStack, snap->stackAndOutText.c_str());
            if (snap->currentLine > 0) jumpEditorToLine(snap->currentLine);
            g.verdictPulse = 1.0f;
            delete snap;
            layoutAll();
            startAnim();
            return 0;
        }

        case WM_APP_STRESS_PROGRESS: {
            int cur = (int)wParam;
            int tot = (int)lParam;
            std::wstring msg = L"正在对拍第 " + std::to_wstring(cur) + L" / " + std::to_wstring(tot) + L" 组...";
            SetWindowTextW(g.hStressLog, msg.c_str());
            g.statusText = msg;
            InvalidateRect(hwnd, &g.rcRightPanel, FALSE);
            return 0;
        }

        case WM_APP_STRESS_DONE: {
            auto* sr = (StressResult*)lParam;
            g.stressRunning = false;
            std::wostringstream out;
            out << sr->message << L"\r\n";
            if (sr->foundHack && !sr->hackInput.empty()) {
                out << L"\r\n--- Hack 输入 ---\r\n" << utf8ToWide(sr->hackInput)
                    << L"\r\n--- 暴力输出 ---\r\n" << utf8ToWide(sr->bruteOutput)
                    << L"\r\n--- 你的输出 ---\r\n" << utf8ToWide(sr->stdOutput);
                SetWindowTextW(g.hInput, utf8ToWide(sr->hackInput).c_str());
                SetWindowTextW(g.hExpected, utf8ToWide(sr->bruteOutput).c_str());
                SetWindowTextW(g.hActual, utf8ToWide(sr->stdOutput).c_str());
                g.verdictStatus = L"WA";
            } else if (sr->finished) {
                g.verdictStatus = L"AC";
            }
            SetWindowTextW(g.hStressLog, out.str().c_str());
            g.statusText = sr->message;
            delete sr;
            layoutAll();
            return 0;
        }

        case WM_APP_AI_DONE: {
            auto* resp = (AiResponse*)lParam;
            g.aiBusy = false;
            SetWindowTextW(g.hAiOutput, resp->text.c_str());
            g.statusText = resp->ok ? L"AI 分析完成" : L"AI 请求未成功，请查看提示";
            delete resp;
            layoutAll();
            return 0;
        }

        case WM_CLOSE:
            if (g.gdb.isRunning()) g.gdb.stop();
            if (g.dirty) saveCurrentFile();
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    {
        using SetDpiCtxFn = BOOL (WINAPI *)(HANDLE);
        auto fn = (SetDpiCtxFn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext");
        if (fn) fn((HANDLE)(INT_PTR)-4); // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
        else SetProcessDPIAware();
    }

    Gdiplus::GdiplusStartupInput gdipIn{};
    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartup(&gdipToken, &gdipIn, nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"OIDE_Native_MainWindow";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(101));
    wc.hIconSm = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(101), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"OIDE — 现代轻量 OI C++ IDE",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, 1280, 820,
        nullptr, nullptr, hInst, nullptr
    );

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        // 查找替换弹窗内按 Enter/Esc 响应
        if (g.hFindDlg && IsWindow(g.hFindDlg) && (msg.hwnd == g.hFindDlg || IsChild(g.hFindDlg, msg.hwnd))) {
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
                SendMessageW(g.hFindDlg, WM_CLOSE, 0, 0);
                continue;
            }
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
                SendMessageW(g.hFindDlg, WM_COMMAND, 311, 0);
                continue;
            }
        }
        // 全局 Dev-C++ 肌肉记忆快捷键拦截
        if (msg.message == WM_KEYDOWN) {
            bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            if (msg.wParam == VK_F2 && GetFocus() == g.hEditor) { toggleBreakpointAtLine(g.cursorLine); continue; }
            if (msg.wParam == VK_F3 && !g.lastFindText.empty()) { findNextInEditor(g.lastFindText); continue; }
            if (msg.wParam == VK_F5) { if (shift) stopDebugSession(); else triggerStartOrContinueDebug(); continue; }
            if (msg.wParam == VK_F7 && g.gdb.isRunning()) { g.gdb.stepInto(); continue; }
            if (msg.wParam == VK_F8 && g.gdb.isRunning()) { if (shift) g.gdb.stepOut(); else g.gdb.stepOver(); continue; }
            if (msg.wParam == VK_RETURN && GetFocus() == g.hDbgWatch) { addWatchExpression(); continue; }
            if (msg.wParam == VK_F9) { triggerAction(0); startAnim(); continue; }
            if (msg.wParam == VK_F10) { triggerAction(2); startAnim(); continue; }
            if (msg.wParam == VK_F11) { triggerAction(1); startAnim(); continue; }
            if (ctrl && shift && msg.wParam == 'F') { formatCppCode(); continue; }
            if (ctrl && shift && msg.wParam == 'T') { cycleContestTimer(); continue; }
            if (ctrl && !shift && msg.wParam == 'F') { showFindReplaceDialog(false); continue; }
            if (ctrl && !shift && msg.wParam == 'H') { showFindReplaceDialog(true); continue; }
            if (ctrl && msg.wParam == 'S') { saveCurrentFile(); continue; }
            if (ctrl && msg.wParam == 'N') { createNewCppFile(); continue; }
            if (ctrl && msg.wParam == 'O') { openFileDialog(); continue; }
            if (ctrl && msg.wParam == 'B') { g.showLeft = !g.showLeft; startAnim(); continue; }
            if (ctrl && !shift && msg.wParam == 'T') { showSnippetMenu(); continue; }
            if (ctrl && msg.wParam == VK_OEM_2 && GetFocus() == g.hEditor) { toggleCommentSelection(); continue; }
            if (ctrl && msg.wParam == 'Z' && GetFocus() == g.hEditor) {
                if (shift) performRedo(); else performUndo();
                continue;
            }
            if (ctrl && msg.wParam == 'Y' && GetFocus() == g.hEditor) { performRedo(); continue; }
            if (ctrl && msg.wParam == VK_RETURN && GetFocus() == g.hAiPrompt) { triggerAiRequest(2); continue; }
            if (ctrl && (msg.wParam == VK_OEM_PLUS || msg.wParam == VK_ADD)) { adjustFontSize(10); continue; }
            if (ctrl && (msg.wParam == VK_OEM_MINUS || msg.wParam == VK_SUBTRACT)) { adjustFontSize(-10); continue; }
            if (ctrl && (msg.wParam == '0' || msg.wParam == VK_NUMPAD0)) { adjustFontSize(0); continue; }
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    Gdiplus::GdiplusShutdown(gdipToken);
    return (int)msg.wParam;
}
