#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <cstdint>

struct FluentTheme {
    bool isDark;
    COLORREF bg;          // 主编辑区画布
    COLORREF chrome;      // 顶部栏/状态栏云母底色
    COLORREF sidebar;     // 左侧文件栏底色
    COLORREF panel;       // 右侧评测栏底色
    COLORREF surface;     // 悬浮卡片/按钮表面
    COLORREF track;       // 分段控制器/进度条凹槽
    COLORREF hover;       // 悬停背景
    COLORREF active;      // 选中项背景
    COLORREF border;      // 柔和细分割线
    COLORREF text;        // 主文字
    COLORREF muted;       // 次要文字
    COLORREF accent;      // Win11 主强调色
    COLORREF accent2;     // 渐变辅色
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
    RGB(19, 22, 28),    // bg
    RGB(14, 16, 21),    // chrome
    RGB(17, 20, 26),    // sidebar
    RGB(21, 24, 31),    // panel
    RGB(30, 35, 44),    // surface
    RGB(15, 18, 24),    // track
    RGB(40, 46, 58),    // hover
    RGB(26, 52, 74),    // active
    RGB(44, 50, 62),    // border
    RGB(232, 236, 244), // text
    RGB(138, 149, 168), // muted
    RGB(76, 194, 255),  // accent
    RGB(40, 152, 245),  // accent2
    RGB(110, 210, 255), // accentHover
    RGB(10, 22, 34),    // accentText
    RGB(92, 102, 122),  // gutterText
    RGB(20, 58, 40),    // acBg
    RGB(110, 231, 183), // acFg
    RGB(68, 26, 32),    // waBg
    RGB(252, 165, 165), // waFg
    RGB(64, 48, 20),    // warnBg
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
    RGB(243, 246, 251), // chrome
    RGB(248, 250, 253), // sidebar
    RGB(247, 249, 252), // panel
    RGB(255, 255, 255), // surface
    RGB(232, 237, 245), // track
    RGB(234, 240, 249), // hover
    RGB(224, 238, 252), // active
    RGB(222, 228, 238), // border
    RGB(24, 31, 44),    // text
    RGB(100, 116, 139), // muted
    RGB(0, 108, 204),   // accent
    RGB(24, 144, 255),  // accent2
    RGB(16, 124, 220),  // accentHover
    RGB(255, 255, 255), // accentText
    RGB(152, 164, 182), // gutterText
    RGB(226, 246, 232), // acBg
    RGB(16, 124, 16),   // acFg
    RGB(254, 233, 233), // waBg
    RGB(196, 43, 28),   // waFg
    RGB(254, 244, 204), // warnBg
    RGB(180, 83, 9),    // warnFg
    RGB(130, 80, 223),  // synKw
    RGB(5, 80, 174),    // synType
    RGB(9, 105, 218),   // synFn
    RGB(17, 99, 41),    // synStr
    RGB(149, 56, 0),    // synNum
    RGB(110, 119, 129), // synCom
    RGB(207, 34, 46),   // synPre
};

inline COLORREF lerpColor(COLORREF a, COLORREF b, float t) {
    t = std::max(0.0f, std::min(1.0f, t));
    int r = (int)(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t + 0.5f);
    int g = (int)(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t + 0.5f);
    int bl = (int)(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t + 0.5f);
    return RGB(r, g, bl);
}

inline Gdiplus::Color toGdipColor(COLORREF c, BYTE a = 255) {
    return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
}

inline void addRoundedRect(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r) {
    if (w <= 0 || h <= 0) return;
    float d = r * 2.0f;
    if (d > w) d = w;
    if (d > h) d = h;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
}

inline void fillRoundedRect(Gdiplus::Graphics& g, const RECT& rc, float r, COLORREF fill, COLORREF border = CLR_INVALID, BYTE fillAlpha = 255) {
    float w = (float)(rc.right - rc.left);
    float h = (float)(rc.bottom - rc.top);
    if (w <= 0 || h <= 0) return;
    Gdiplus::GraphicsPath path;
    addRoundedRect(path, (float)rc.left, (float)rc.top, w, h, r);
    Gdiplus::SolidBrush brush(toGdipColor(fill, fillAlpha));
    g.FillPath(&brush, &path);
    if (border != CLR_INVALID) {
        Gdiplus::Pen pen(toGdipColor(border), 1.0f);
        g.DrawPath(&pen, &path);
    }
}

inline void fillGradientRoundedRect(Gdiplus::Graphics& g, const RECT& rc, float r, COLORREF c1, COLORREF c2, COLORREF border = CLR_INVALID) {
    float w = (float)(rc.right - rc.left);
    float h = (float)(rc.bottom - rc.top);
    if (w <= 0 || h <= 0) return;
    Gdiplus::GraphicsPath path;
    addRoundedRect(path, (float)rc.left, (float)rc.top, w, h, r);
    Gdiplus::LinearGradientBrush brush(
        Gdiplus::PointF((float)rc.left, (float)rc.top),
        Gdiplus::PointF((float)rc.right, (float)rc.bottom),
        toGdipColor(c1),
        toGdipColor(c2)
    );
    g.FillPath(&brush, &path);
    if (border != CLR_INVALID) {
        Gdiplus::Pen pen(toGdipColor(border), 1.0f);
        g.DrawPath(&pen, &path);
    }
}

inline void applyDwmTheme(HWND hwnd, bool isDark) {
    BOOL dark = isDark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
    DWORD corner = 2;
    DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));
}
