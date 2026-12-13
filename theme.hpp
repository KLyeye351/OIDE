#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <cstdint>

struct FluentTheme {
    bool isDark;
    COLORREF bg;          // 主编辑区背景
    COLORREF chrome;      // 顶部栏/状态栏背景
    COLORREF sidebar;     // 左侧文件栏背景
    COLORREF panel;       // 右侧评测栏背景
    COLORREF surface;     // 控件/卡片表面
    COLORREF hover;       // 悬停背景
    COLORREF active;      // 选中项背景
    COLORREF border;      // 细分割线
    COLORREF text;        // 主文字
    COLORREF muted;       // 次要文字
    COLORREF accent;      // Win11 强调色
    COLORREF accentHover; // 强调色悬停
    COLORREF accentText;  // 强调色按钮文字
    COLORREF gutterText;  // 行号文字
    COLORREF acBg;
    COLORREF acFg;
    COLORREF waBg;
    COLORREF waFg;
    COLORREF warnBg;
    COLORREF warnFg;
    // C++ 语法高亮颜色
    COLORREF synKw;
    COLORREF synType;
    COLORREF synFn;
    COLORREF synStr;
    COLORREF synNum;
    COLORREF synCom;
    COLORREF synPre;
};

inline const FluentTheme THEME_DARK = {
    true,
    RGB(24, 26, 31),    // bg
    RGB(19, 21, 26),    // chrome
    RGB(22, 24, 29),    // sidebar
    RGB(27, 30, 36),    // panel
    RGB(34, 38, 46),    // surface
    RGB(42, 47, 56),    // hover
    RGB(30, 56, 74),    // active
    RGB(46, 51, 61),    // border
    RGB(230, 233, 239), // text
    RGB(139, 148, 165), // muted
    RGB(76, 194, 255),  // accent
    RGB(102, 204, 255), // accentHover
    RGB(11, 25, 36),    // accentText
    RGB(96, 106, 124),  // gutterText
    RGB(22, 60, 40),    // acBg
    RGB(110, 231, 183), // acFg
    RGB(68, 28, 32),    // waBg
    RGB(252, 165, 165), // waFg
    RGB(66, 50, 22),    // warnBg
    RGB(252, 211, 77),  // warnFg
    RGB(198, 120, 221), // synKw
    RGB(86, 182, 194),  // synType
    RGB(97, 175, 239),  // synFn
    RGB(152, 195, 121), // synStr
    RGB(209, 154, 102), // synNum
    RGB(99, 109, 131),  // synCom
    RGB(224, 108, 117), // synPre
};

inline const FluentTheme THEME_LIGHT = {
    false,
    RGB(255, 255, 255), // bg
    RGB(238, 242, 246), // chrome
    RGB(245, 247, 250), // sidebar
    RGB(248, 250, 252), // panel
    RGB(255, 255, 255), // surface
    RGB(228, 234, 242), // hover
    RGB(219, 235, 250), // active
    RGB(218, 224, 232), // border
    RGB(30, 36, 48),    // text
    RGB(100, 116, 139), // muted
    RGB(0, 103, 192),   // accent
    RGB(20, 118, 206),  // accentHover
    RGB(255, 255, 255), // accentText
    RGB(148, 163, 184), // gutterText
    RGB(225, 245, 230), // acBg
    RGB(16, 124, 16),   // acFg
    RGB(253, 232, 232), // waBg
    RGB(196, 43, 28),   // waFg
    RGB(254, 243, 199), // warnBg
    RGB(180, 83, 9),    // warnFg
    RGB(130, 80, 223),  // synKw
    RGB(5, 80, 174),    // synType
    RGB(9, 105, 218),   // synFn
    RGB(17, 99, 41),    // synStr
    RGB(149, 56, 0),    // synNum
    RGB(110, 119, 129), // synCom
    RGB(207, 34, 46),   // synPre
};

inline Gdiplus::Color toGdipColor(COLORREF c, BYTE a = 255) {
    return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
}

inline void addRoundedRect(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r) {
    float d = r * 2.0f;
    if (d > w) d = w;
    if (d > h) d = h;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
}

inline void fillRoundedRect(Gdiplus::Graphics& g, const RECT& rc, float r, COLORREF fill, COLORREF border = CLR_INVALID) {
    Gdiplus::GraphicsPath path;
    addRoundedRect(path, (float)rc.left, (float)rc.top, (float)(rc.right - rc.left), (float)(rc.bottom - rc.top), r);
    Gdiplus::SolidBrush brush(toGdipColor(fill));
    g.FillPath(&brush, &path);
    if (border != CLR_INVALID) {
        Gdiplus::Pen pen(toGdipColor(border), 1.0f);
        g.DrawPath(&pen, &path);
    }
}

inline void applyDwmTheme(HWND hwnd, bool isDark) {
    BOOL dark = isDark ? TRUE : FALSE;
    // DWMWA_USE_IMMERSIVE_DARK_MODE = 20
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
    // DWMWA_WINDOW_CORNER_PREFERENCE = 33, DWMWCP_ROUND = 2
    DWORD corner = 2;
    DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));
}
