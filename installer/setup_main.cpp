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
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <dwmapi.h>
#include <objidl.h>
#include <gdiplus.h>

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

constexpr UINT WM_SETUP_PROGRESS = WM_APP + 201;
constexpr UINT WM_SETUP_DONE     = WM_APP + 202;

constexpr int IDC_DIR_EDIT    = 101;
constexpr int IDC_BROWSE_BTN  = 102;
constexpr int IDC_CHK_DESKTOP = 103;
constexpr int IDC_CHK_PATH    = 104;
constexpr int IDC_CHK_LAUNCH  = 105;

struct SetupState {
    HWND hwnd = nullptr;
    HWND hDirEdit = nullptr;
    HWND hChkDesktop = nullptr;
    HWND hChkPath = nullptr;
    HWND hChkLaunch = nullptr;

    int dpi = 96;
    HFONT hTitleFont = nullptr;
    HFONT hUiFont = nullptr;
    HFONT hBoldFont = nullptr;
    HBRUSH hBgBrush = nullptr;
    HBRUSH hSurfaceBrush = nullptr;

    bool installing = false;
    bool finished = false;
    bool success = false;
    int progress = 0; // 0..100
    std::wstring status = L"准备就绪：将安装 OIDE 原生编辑器与内置 MinGW-w64 (GCC 16.1.0) C++ 环境";
    std::wstring installedExe;

    RECT rcBrowse{};
    RECT rcInstallBtn{};
    RECT rcProgress{};
    int hoverBtn = 0; // 1=browse, 2=install
};

static SetupState g;

static int S(int px) { return MulDiv(px, g.dpi, 96); }

static std::wstring getWindowTextWStr(HWND h) {
    int len = GetWindowTextLengthW(h);
    if (len <= 0) return L"";
    std::wstring buf(len + 1, L'\0');
    GetWindowTextW(h, &buf[0], len + 1);
    buf.resize(len);
    return buf;
}

static bool createShortcut(const fs::path& lnkPath, const fs::path& targetExe, const fs::path& workDir, const std::wstring& desc) {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool needUninit = SUCCEEDED(hr);
    bool ok = false;
    IShellLinkW* psl = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**)&psl))) {
        psl->SetPath(targetExe.wstring().c_str());
        psl->SetWorkingDirectory(workDir.wstring().c_str());
        psl->SetDescription(desc.c_str());
        psl->SetIconLocation(targetExe.wstring().c_str(), 0);
        IPersistFile* ppf = nullptr;
        if (SUCCEEDED(psl->QueryInterface(IID_IPersistFile, (void**)&ppf))) {
            std::error_code ec;
            fs::create_directories(lnkPath.parent_path(), ec);
            if (SUCCEEDED(ppf->Save(lnkPath.wstring().c_str(), TRUE))) ok = true;
            ppf->Release();
        }
        psl->Release();
    }
    if (needUninit) CoUninitialize();
    return ok;
}

static void addDirToUserPath(const fs::path& binDir) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Environment", 0, KEY_READ | KEY_WRITE, &hKey) != ERROR_SUCCESS) {
        return;
    }
    DWORD type = REG_EXPAND_SZ;
    DWORD bytes = 0;
    std::wstring cur;
    if (RegQueryValueExW(hKey, L"Path", nullptr, &type, nullptr, &bytes) == ERROR_SUCCESS && bytes > 0) {
        cur.resize(bytes / sizeof(wchar_t), L'\0');
        RegQueryValueExW(hKey, L"Path", nullptr, &type, (LPBYTE)&cur[0], &bytes);
        while (!cur.empty() && cur.back() == L'\0') cur.pop_back();
    }
    std::wstring add = binDir.wstring();
    if (cur.find(add) == std::wstring::npos) {
        std::wstring next = cur.empty() ? add : (cur.back() == L';' ? (cur + add) : (cur + L";" + add));
        RegSetValueExW(hKey, L"Path", 0, REG_EXPAND_SZ, (const BYTE*)next.c_str(), (DWORD)((next.size() + 1) * sizeof(wchar_t)));
        DWORD_PTR res = 0;
        SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"Environment", SMTO_ABORTIFHUNG, 1000, &res);
    }
    RegCloseKey(hKey);
}

static bool runHiddenProcess(const std::wstring& cmdLine, const fs::path& cwd) {
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = cmdLine;
    if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        cwd.empty() ? nullptr : cwd.wstring().c_str(), &si, &pi)) {
        return false;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code == 0;
}

struct InstallTask {
    HWND hwnd;
    fs::path installDir;
    bool createDesktop;
    bool addToPath;
    bool launchAfter;
};

static bool executeInstallCore(const InstallTask& task, std::wstring& errOut) {
    auto report = [&](int pct, const wchar_t* msg) {
        if (task.hwnd) {
            auto* s = new std::wstring(msg);
            PostMessageW(task.hwnd, WM_SETUP_PROGRESS, (WPARAM)pct, (LPARAM)s);
        }
    };

    report(5, L"正在读取内嵌安装包数据...");
    wchar_t selfPathBuf[MAX_PATH];
    GetModuleFileNameW(nullptr, selfPathBuf, MAX_PATH);

    std::ifstream self(selfPathBuf, std::ios::binary | std::ios::ate);
    if (!self) { errOut = L"无法读取安装程序自身文件。"; return false; }
    uint64_t totalSize = (uint64_t)self.tellg();
    if (totalSize < 32) { errOut = L"安装包数据损坏。"; return false; }

    self.seekg((std::streamoff)(totalSize - 16), std::ios::beg);
    char magic[8]{};
    uint64_t payloadOffset = 0;
    self.read(magic, 8);
    self.read((char*)&payloadOffset, 8);
    if (std::memcmp(magic, "OIDEINST", 8) != 0 || payloadOffset >= totalSize - 16) {
        errOut = L"未在安装程序中找到内嵌的 OIDE + MinGW 数据包。";
        return false;
    }

    uint64_t payloadSize = (totalSize - 16) - payloadOffset;
    wchar_t tempDir[MAX_PATH];
    GetTempPathW(MAX_PATH, tempDir);
    fs::path tempTar = fs::path(tempDir) / L"oide_setup_payload.tar.gz";

    self.seekg((std::streamoff)payloadOffset, std::ios::beg);
    std::ofstream outTar(tempTar, std::ios::binary | std::ios::trunc);
    if (!outTar) { errOut = L"无法写入临时目录。"; return false; }

    char buf[65536];
    uint64_t copied = 0;
    while (copied < payloadSize) {
        size_t chunk = (size_t)std::min<uint64_t>(sizeof(buf), payloadSize - copied);
        self.read(buf, (std::streamsize)chunk);
        outTar.write(buf, (std::streamsize)chunk);
        copied += chunk;
        int pct = 5 + (int)(copied * 30 / payloadSize);
        if ((copied & 0xFFFFF) == 0) report(pct, L"正在提取 OIDE 与 MinGW-w64 压缩包...");
    }
    outTar.close();
    self.close();

    report(40, L"正在解压部署 OIDE 与 MinGW-w64 C++ 编译环境（请稍候）...");
    std::error_code ec;
    fs::create_directories(task.installDir, ec);
    if (ec) {
        errOut = L"无法创建安装目录：" + task.installDir.wstring();
        fs::remove(tempTar, ec);
        return false;
    }

    std::wstring tarCmd = L"C:\\Windows\\System32\\tar.exe -xzf \"" + tempTar.wstring() + L"\" -C \"" + task.installDir.wstring() + L"\"";
    bool tarOk = runHiddenProcess(tarCmd, task.installDir);
    fs::remove(tempTar, ec);
    if (!tarOk) {
        errOut = L"解压安装包失败，请检查目标目录写入权限或磁盘空间。";
        return false;
    }

    fs::path exePath = task.installDir / L"OIDE.exe";
    fs::path binDir = task.installDir / L"mingw64" / L"bin";

    report(85, L"正在创建快捷方式与卸载脚本...");
    if (task.createDesktop) {
        PWSTR desktopPath = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desktopPath))) {
            createShortcut(fs::path(desktopPath) / L"OIDE.lnk", exePath, task.installDir, L"OIDE 现代轻量 OI C++ IDE");
            CoTaskMemFree(desktopPath);
        }
    }
    PWSTR startMenu = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Programs, 0, nullptr, &startMenu))) {
        createShortcut(fs::path(startMenu) / L"OIDE" / L"OIDE.lnk", exePath, task.installDir, L"OIDE 现代轻量 OI C++ IDE");
        CoTaskMemFree(startMenu);
    }

    // 写入极简卸载脚本
    {
        std::ofstream uninst(task.installDir / L"卸载OIDE.bat", std::ios::binary | std::ios::trunc);
        uninst << "@echo off\r\n"
               << "echo 正在卸载 OIDE...\r\n"
               << "del /f /q \"%USERPROFILE%\\Desktop\\OIDE.lnk\" 2>nul\r\n"
               << "rmdir /s /q \"%APPDATA%\\Microsoft\\Windows\\Start Menu\\Programs\\OIDE\" 2>nul\r\n"
               << "cd /d \"%TEMP%\"\r\n"
               << "rmdir /s /q \"" << task.installDir.string() << "\"\r\n"
               << "echo 卸载完成！\r\n"
               << "pause\r\n";
    }

    if (task.addToPath) {
        report(93, L"正在将 MinGW-w64 (g++) 写入当前用户环境变量 PATH...");
        addDirToUserPath(binDir);
    }

    report(100, L"安装完成！OIDE 与 C++ 编译环境已就绪。");
    return true;
}

static DWORD WINAPI installWorker(LPVOID param) {
    auto* task = (InstallTask*)param;
    std::wstring err;
    bool ok = executeInstallCore(*task, err);
    auto* msg = new std::wstring(ok ? (task->installDir / L"OIDE.exe").wstring() : err);
    bool launch = ok && task->launchAfter;
    HWND hwnd = task->hwnd;
    delete task;
    PostMessageW(hwnd, WM_SETUP_DONE, (WPARAM)(ok ? (launch ? 2 : 1) : 0), (LPARAM)msg);
    return 0;
}

static void fillRoundRect(Gdiplus::Graphics& gdip, const RECT& r, float rad, COLORREF fill, COLORREF border = CLR_INVALID) {
    Gdiplus::GraphicsPath p;
    float x = (float)r.left, y = (float)r.top, w = (float)(r.right - r.left), h = (float)(r.bottom - r.top), d = rad * 2;
    p.AddArc(x, y, d, d, 180, 90);
    p.AddArc(x + w - d, y, d, d, 270, 90);
    p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    p.AddArc(x, y + h - d, d, d, 90, 90);
    p.CloseFigure();
    Gdiplus::SolidBrush br(Gdiplus::Color(255, GetRValue(fill), GetGValue(fill), GetBValue(fill)));
    gdip.FillPath(&br, &p);
    if (border != CLR_INVALID) {
        Gdiplus::Pen pen(Gdiplus::Color(255, GetRValue(border), GetGValue(border), GetBValue(border)), 1.0f);
        gdip.DrawPath(&pen, &p);
    }
}

static LRESULT CALLBACK SetupWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            g.hwnd = hwnd;
            using GetDpiFn = UINT (WINAPI *)(HWND);
            auto fn = (GetDpiFn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
            g.dpi = fn ? (int)fn(hwnd) : 96;

            BOOL dark = FALSE;
            DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
            DWORD corner = 2;
            DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));

            g.hTitleFont = CreateFontW(-S(22), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
            g.hUiFont = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
            g.hBoldFont = CreateFontW(-S(14), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
            g.hBgBrush = CreateSolidBrush(RGB(248, 250, 252));
            g.hSurfaceBrush = CreateSolidBrush(RGB(255, 255, 255));

            wchar_t localApp[MAX_PATH]{};
            std::wstring defDir = L"C:\\OIDE";
            if (GetEnvironmentVariableW(L"LOCALAPPDATA", localApp, MAX_PATH) > 0) {
                defDir = std::wstring(localApp) + L"\\OIDE";
            }

            HINSTANCE hInst = GetModuleHandleW(nullptr);
            g.hDirEdit = CreateWindowExW(0, L"EDIT", defDir.c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                         S(28), S(122), S(388), S(28), hwnd, (HMENU)IDC_DIR_EDIT, hInst, nullptr);
            SendMessageW(g.hDirEdit, WM_SETFONT, (WPARAM)g.hUiFont, TRUE);

            g.hChkDesktop = CreateWindowExW(0, L"BUTTON", L"创建桌面快捷方式 (OIDE)", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                            S(28), S(166), S(460), S(24), hwnd, (HMENU)IDC_CHK_DESKTOP, hInst, nullptr);
            g.hChkPath = CreateWindowExW(0, L"BUTTON", L"将内置 MinGW-w64 (g++) 写入当前用户环境变量 PATH", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                         S(28), S(194), S(460), S(24), hwnd, (HMENU)IDC_CHK_PATH, hInst, nullptr);
            g.hChkLaunch = CreateWindowExW(0, L"BUTTON", L"安装完成后立即启动 OIDE", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                           S(28), S(222), S(460), S(24), hwnd, (HMENU)IDC_CHK_LAUNCH, hInst, nullptr);
            for (HWND h : { g.hChkDesktop, g.hChkPath, g.hChkLaunch }) {
                SendMessageW(h, WM_SETFONT, (WPARAM)g.hUiFont, TRUE);
                SendMessageW(h, BM_SETCHECK, BST_CHECKED, 0);
            }

            g.rcBrowse = { S(426), S(121), S(504), S(151) };
            g.rcProgress = { S(28), S(278), S(504), S(288) };
            g.rcInstallBtn = { S(364), S(306), S(504), S(342) };
            return 0;
        }

        case WM_CTLCOLOREDIT: {
            HDC hdc = (HDC)wParam;
            SetTextColor(hdc, RGB(30, 36, 48));
            SetBkColor(hdc, RGB(255, 255, 255));
            return (LRESULT)g.hSurfaceBrush;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC hdc = (HDC)wParam;
            SetTextColor(hdc, RGB(30, 36, 48));
            SetBkColor(hdc, RGB(248, 250, 252));
            return (LRESULT)g.hBgBrush;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            int W = rc.right - rc.left, H = rc.bottom - rc.top;

            HDC mem = CreateCompatibleDC(hdc);
            HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H);
            HBITMAP old = (HBITMAP)SelectObject(mem, bmp);

            FillRect(mem, &rc, g.hBgBrush);
            SetBkMode(mem, TRANSPARENT);
            {
                Gdiplus::Graphics gdip(mem);
                gdip.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

                // Logo 徽章
                RECT logoRc = { S(28), S(24), S(68), S(64) };
                fillRoundRect(gdip, logoRc, (float)S(10), RGB(0, 103, 192));
                SelectObject(mem, g.hTitleFont);
                SetTextColor(mem, RGB(255, 255, 255));
                DrawTextW(mem, L"O", -1, &logoRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                RECT titleRc = { S(82), S(20), W - S(28), S(50) };
                SetTextColor(mem, RGB(24, 30, 42));
                DrawTextW(mem, L"OIDE 安装向导", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

                RECT subRc = { S(82), S(50), W - S(28), S(72) };
                SelectObject(mem, g.hUiFont);
                SetTextColor(mem, RGB(100, 116, 139));
                DrawTextW(mem, L"内置 MinGW-w64 (GCC 16.1.0) C++ 编译环境 · 无环境电脑直接运行", -1, &subRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

                RECT lblDir = { S(28), S(98), W - S(28), S(118) };
                SetTextColor(mem, RGB(71, 85, 105));
                DrawTextW(mem, L"安装位置：", -1, &lblDir, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

                // 输入框边框
                RECT editFrame = { S(27), S(121), S(417), S(151) };
                HBRUSH bdBr = CreateSolidBrush(RGB(203, 213, 225));
                FrameRect(mem, &editFrame, bdBr);
                DeleteObject(bdBr);

                // 浏览按钮
                fillRoundRect(gdip, g.rcBrowse, (float)S(6), g.hoverBtn == 1 ? RGB(236, 241, 248) : RGB(255, 255, 255), RGB(203, 213, 225));
                SelectObject(mem, g.hUiFont);
                SetTextColor(mem, RGB(30, 36, 48));
                RECT brt = g.rcBrowse;
                DrawTextW(mem, L"浏览...", -1, &brt, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                // 状态提示文字
                RECT stRc = { S(28), S(254), W - S(28), S(274) };
                SetTextColor(mem, g.finished ? (g.success ? RGB(16, 124, 16) : RGB(196, 43, 28)) : RGB(100, 116, 139));
                DrawTextW(mem, g.status.c_str(), -1, &stRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

                // 进度条轨道与填充
                fillRoundRect(gdip, g.rcProgress, (float)S(5), RGB(226, 232, 240));
                if (g.progress > 0) {
                    int pw = (int)((g.rcProgress.right - g.rcProgress.left) * g.progress / 100);
                    if (pw >= S(10)) {
                        RECT fillRc = { g.rcProgress.left, g.rcProgress.top, g.rcProgress.left + pw, g.rcProgress.bottom };
                        fillRoundRect(gdip, fillRc, (float)S(5), g.finished && !g.success ? RGB(196, 43, 28) : RGB(0, 103, 192));
                    }
                }

                // 主操作按钮
                COLORREF btnCol = g.installing ? RGB(203, 213, 225) : (g.hoverBtn == 2 ? RGB(20, 118, 206) : RGB(0, 103, 192));
                fillRoundRect(gdip, g.rcInstallBtn, (float)S(7), btnCol);
                SelectObject(mem, g.hBoldFont);
                SetTextColor(mem, g.installing ? RGB(100, 116, 139) : RGB(255, 255, 255));
                RECT ibt = g.rcInstallBtn;
                const wchar_t* btnTxt = g.installing ? L"正在安装..." : (g.finished ? L"完成" : L"立即安装");
                DrawTextW(mem, btnTxt, -1, &ibt, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }

            BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_MOUSEMOVE: {
            POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            int next = 0;
            if (!g.installing && PtInRect(&g.rcBrowse, pt)) next = 1;
            else if (!g.installing && PtInRect(&g.rcInstallBtn, pt)) next = 2;
            if (next != g.hoverBtn) {
                g.hoverBtn = next;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            SetCursor(LoadCursorW(nullptr, next ? IDC_HAND : IDC_ARROW));
            return 0;
        }

        case WM_LBUTTONDOWN: {
            POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            if (!g.installing && !g.finished && PtInRect(&g.rcBrowse, pt)) {
                BROWSEINFOW bi{};
                bi.hwndOwner = hwnd;
                bi.lpszTitle = L"选择 OIDE 安装目录";
                bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
                PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
                if (pidl) {
                    wchar_t path[MAX_PATH]{};
                    if (SHGetPathFromIDListW(pidl, path)) {
                        fs::path p = fs::path(path) / L"OIDE";
                        SetWindowTextW(g.hDirEdit, p.wstring().c_str());
                    }
                    CoTaskMemFree(pidl);
                }
                return 0;
            }
            if (!g.installing && PtInRect(&g.rcInstallBtn, pt)) {
                if (g.finished) {
                    DestroyWindow(hwnd);
                    return 0;
                }
                std::wstring dir = getWindowTextWStr(g.hDirEdit);
                if (dir.empty()) {
                    MessageBoxW(hwnd, L"请输入有效的安装路径。", L"提示", MB_OK | MB_ICONWARNING);
                    return 0;
                }
                g.installing = true;
                g.progress = 2;
                EnableWindow(g.hDirEdit, FALSE);
                EnableWindow(g.hChkDesktop, FALSE);
                EnableWindow(g.hChkPath, FALSE);
                EnableWindow(g.hChkLaunch, FALSE);
                InvalidateRect(hwnd, nullptr, FALSE);

                auto* task = new InstallTask{
                    hwnd,
                    fs::path(dir),
                    SendMessageW(g.hChkDesktop, BM_GETCHECK, 0, 0) == BST_CHECKED,
                    SendMessageW(g.hChkPath, BM_GETCHECK, 0, 0) == BST_CHECKED,
                    SendMessageW(g.hChkLaunch, BM_GETCHECK, 0, 0) == BST_CHECKED
                };
                HANDLE th = CreateThread(nullptr, 0, installWorker, task, 0, nullptr);
                if (th) CloseHandle(th);
            }
            return 0;
        }

        case WM_SETUP_PROGRESS: {
            g.progress = (int)wParam;
            auto* s = (std::wstring*)lParam;
            g.status = *s;
            delete s;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_SETUP_DONE: {
            int res = (int)wParam;
            auto* s = (std::wstring*)lParam;
            g.installing = false;
            g.finished = true;
            g.success = (res > 0);
            if (g.success) {
                g.progress = 100;
                g.installedExe = *s;
                g.status = L"✓ 安装成功！已部署 OIDE 与 MinGW-w64 C++ 环境。";
                if (res == 2) {
                    ShellExecuteW(nullptr, L"open", g.installedExe.c_str(), nullptr,
                                  fs::path(g.installedExe).parent_path().wstring().c_str(), SW_SHOWNORMAL);
                    delete s;
                    DestroyWindow(hwnd);
                    return 0;
                }
            } else {
                g.status = L"✗ " + *s;
            }
            delete s;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_CLOSE:
            if (g.installing) return 0;
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR lpCmdLine, int nCmdShow) {
    // 支持静默安装参数：OIDE_Setup.exe --silent "C:\TargetDir"
    std::wstring cmd = lpCmdLine ? lpCmdLine : L"";
    size_t pos = cmd.find(L"--silent ");
    if (pos != std::wstring::npos) {
        std::wstring dir = cmd.substr(pos + 9);
        while (!dir.empty() && (dir.front() == L' ' || dir.front() == L'"')) dir.erase(dir.begin());
        while (!dir.empty() && (dir.back() == L' ' || dir.back() == L'"')) dir.pop_back();
        InstallTask t{ nullptr, fs::path(dir), false, false, false };
        std::wstring err;
        return executeInstallCore(t, err) ? 0 : 1;
    }

    {
        using SetDpiCtxFn = BOOL (WINAPI *)(HANDLE);
        auto fn = (SetDpiCtxFn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext");
        if (fn) fn((HANDLE)(INT_PTR)-4);
        else SetProcessDPIAware();
    }

    Gdiplus::GdiplusStartupInput gdipIn{};
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &gdipIn, nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = SetupWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"OIDE_Setup_Wizard";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(101));
    wc.hIconSm = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(101), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    RegisterClassExW(&wc);

    int dpi = 96;
    HDC sc = GetDC(nullptr);
    dpi = GetDeviceCaps(sc, LOGPIXELSX);
    ReleaseDC(nullptr, sc);
    int w = MulDiv(548, dpi, 96);
    int h = MulDiv(402, dpi, 96);
    int sx = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;

    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"OIDE 安装向导",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
        sx, sy, w, h, nullptr, nullptr, hInst, nullptr
    );
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    Gdiplus::GdiplusShutdown(token);
    return 0;
}
