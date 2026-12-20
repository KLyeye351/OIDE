#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

inline std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

inline std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

inline std::string readFileUtf8(const fs::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs) return "";
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

inline bool writeFileUtf8(const fs::path& p, const std::string& data) {
    std::error_code ec;
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    ofs.write(data.data(), (std::streamsize)data.size());
    return ofs.good();
}

struct ProcResult {
    bool started = false;
    bool timedOut = false;
    int exitCode = -1;
    int elapsedMs = 0;
    std::string stdoutStr;
    std::string stderrStr;
    bool truncated = false;
};

namespace detail {
struct PipeReadArg {
    HANDLE hPipe;
    std::string* out;
    size_t maxBytes;
    bool truncated = false;
};

inline DWORD WINAPI pipeReaderThread(LPVOID param) {
    auto* arg = (PipeReadArg*)param;
    char buf[4096];
    DWORD n = 0;
    while (ReadFile(arg->hPipe, buf, sizeof(buf), &n, nullptr) && n > 0) {
        if (arg->out->size() < arg->maxBytes) {
            size_t take = std::min((size_t)n, arg->maxBytes - arg->out->size());
            arg->out->append(buf, take);
            if (take < n) arg->truncated = true;
        } else {
            arg->truncated = true;
        }
    }
    return 0;
}

struct PipeWriteArg {
    HANDLE hPipe;
    std::string data;
};

inline DWORD WINAPI pipeWriterThread(LPVOID param) {
    auto* arg = (PipeWriteArg*)param;
    size_t off = 0;
    while (off < arg->data.size()) {
        DWORD w = 0;
        if (!WriteFile(arg->hPipe, arg->data.data() + off, (DWORD)(arg->data.size() - off), &w, nullptr) || w == 0)
            break;
        off += w;
    }
    CloseHandle(arg->hPipe);
    delete arg;
    return 0;
}
} // namespace detail

inline ProcResult runWin32Process(const std::wstring& cmdLine, const fs::path& cwd, const std::string& stdinData, int timeoutMs) {
    ProcResult res;
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE inR = nullptr, inW = nullptr;
    HANDLE outR = nullptr, outW = nullptr;
    HANDLE errR = nullptr, errW = nullptr;
    if (!CreatePipe(&inR, &inW, &sa, 0) || !CreatePipe(&outR, &outW, &sa, 0) || !CreatePipe(&errR, &errW, &sa, 0)) {
        return res;
    }
    SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(outR, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(errR, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = inR;
    si.hStdOutput = outW;
    si.hStdError = errW;

    PROCESS_INFORMATION pi{};
    std::wstring cmd = cmdLine;
    LARGE_INTEGER freq{}, t0{}, t1{};
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);

    BOOL ok = CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                             cwd.empty() ? nullptr : cwd.wstring().c_str(), &si, &pi);
    CloseHandle(inR);
    CloseHandle(outW);
    CloseHandle(errW);

    if (!ok) {
        CloseHandle(inW);
        CloseHandle(outR);
        CloseHandle(errR);
        return res;
    }

    res.started = true;
    HANDLE hW = CreateThread(nullptr, 0, detail::pipeWriterThread, new detail::PipeWriteArg{inW, stdinData}, 0, nullptr);
    detail::PipeReadArg outArg{outR, &res.stdoutStr, 256 * 1024, false};
    detail::PipeReadArg errArg{errR, &res.stderrStr, 64 * 1024, false};
    HANDLE hO = CreateThread(nullptr, 0, detail::pipeReaderThread, &outArg, 0, nullptr);
    HANDLE hE = CreateThread(nullptr, 0, detail::pipeReaderThread, &errArg, 0, nullptr);

    DWORD w = WaitForSingleObject(pi.hProcess, timeoutMs > 0 ? (DWORD)timeoutMs : INFINITE);
    if (w == WAIT_TIMEOUT) {
        res.timedOut = true;
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 1000);
    }

    QueryPerformanceCounter(&t1);
    res.elapsedMs = (int)((t1.QuadPart - t0.QuadPart) * 1000.0 / freq.QuadPart);

    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    res.exitCode = (int)code;

    if (hW) { WaitForSingleObject(hW, 500); CloseHandle(hW); }
    if (hO) { WaitForSingleObject(hO, 1500); CloseHandle(hO); }
    if (hE) { WaitForSingleObject(hE, 1500); CloseHandle(hE); }

    CloseHandle(outR);
    CloseHandle(errR);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    res.truncated = outArg.truncated;
    return res;
}

struct CompilerInfo {
    bool found = false;
    std::wstring path;
    std::wstring version = L"未检测到 MinGW g++";
};

inline void prependDirToProcessPath(const fs::path& dir) {
    if (dir.empty()) return;
    std::error_code ec;
    if (!fs::exists(dir, ec)) return;
    DWORD need = GetEnvironmentVariableW(L"PATH", nullptr, 0);
    std::wstring cur(need, L'\0');
    if (need > 0) {
        GetEnvironmentVariableW(L"PATH", &cur[0], need);
        if (!cur.empty() && cur.back() == L'\0') cur.pop_back();
    }
    std::wstring dirStr = dir.wstring();
    if (cur.find(dirStr) == std::wstring::npos) {
        std::wstring next = dirStr + L";" + cur;
        SetEnvironmentVariableW(L"PATH", next.c_str());
    }
}

inline CompilerInfo detectMinGW(const fs::path& exeDir) {
    CompilerInfo info;
    // 若存在随安装包内置的 mingw64\bin，优先注入当前进程 PATH，确保无环境电脑零配置可用
    fs::path bundledBin = exeDir / L"mingw64" / L"bin";
    prependDirToProcessPath(bundledBin);

    std::vector<std::wstring> candidates;
    wchar_t envBuf[1024];
    if (GetEnvironmentVariableW(L"OIDE_GPP", envBuf, 1024) > 0) candidates.push_back(envBuf);
    candidates.push_back((bundledBin / L"g++.exe").wstring());
    candidates.push_back(L"g++");
    candidates.push_back(L"D:\\mingw64\\bin\\g++.exe");
    candidates.push_back(L"C:\\mingw64\\bin\\g++.exe");
    candidates.push_back(L"C:\\msys64\\mingw64\\bin\\g++.exe");
    candidates.push_back(L"C:\\Program Files (x86)\\Dev-Cpp\\MinGW64\\bin\\g++.exe");

    for (const auto& c : candidates) {
        ProcResult r = runWin32Process(L"\"" + c + L"\" --version", exeDir, "", 4000);
        if (r.started && r.exitCode == 0 && !r.stdoutStr.empty()) {
            size_t pos = r.stdoutStr.find_first_of("\r\n");
            std::string first = pos == std::string::npos ? r.stdoutStr : r.stdoutStr.substr(0, pos);
            info.found = true;
            info.path = c;
            info.version = utf8ToWide(first);
            // 也把实际探测到的编译器 bin 目录加入进程 PATH，保障编译产物运行不缺 DLL
            fs::path p(c);
            if (p.has_parent_path()) prependDirToProcessPath(p.parent_path());
            return info;
        }
    }
    return info;
}

inline std::string normalizeOIOutput(const std::string& raw) {
    std::vector<std::string> lines;
    std::string cur;
    for (char ch : raw) {
        if (ch == '\r') continue;
        if (ch == '\n') {
            while (!cur.empty() && (cur.back() == ' ' || cur.back() == '\t')) cur.pop_back();
            lines.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(ch);
        }
    }
    while (!cur.empty() && (cur.back() == ' ' || cur.back() == '\t')) cur.pop_back();
    lines.push_back(cur);
    while (!lines.empty() && lines.back().empty()) lines.pop_back();
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (i) out.push_back('\n');
        out += lines[i];
    }
    return out;
}

struct CompilePreset {
    const wchar_t* label;
    const wchar_t* flags;
};

inline const CompilePreset PRESETS[] = {
    { L"NOI C++14 (-O2)", L"-std=c++14 -O2" },
    { L"C++17 (-O2 -Wall)", L"-std=c++17 -O2 -Wall -Wextra" },
    { L"C++20 (-O2)", L"-std=c++20 -O2 -Wall" },
    { L"Debug (-g -O0 -DLOCAL)", L"-std=c++14 -g -O0 -Wall -Wextra -DLOCAL" },
};
inline constexpr int PRESET_COUNT = 4;

struct RunVerdict {
    bool compiled = false;
    int compileMs = 0;
    int runMs = 0;
    int firstErrorLine = -1;
    std::wstring firstErrorMsg;
    std::wstring status;   // L"AC", L"WA", L"TLE", L"RE", L"OK", L"CE"
    std::wstring actual;
    std::wstring compileLog;
    fs::path exePath;
};

inline void parseFirstGccErrorLine(const std::string& stderrStr, const std::string& fileName, int& outLine, std::wstring& outMsg) {
    outLine = -1;
    outMsg.clear();
    std::istringstream iss(stderrStr);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t pos = line.find(fileName + ":");
        if (pos == std::string::npos) continue;
        size_t p1 = pos + fileName.size() + 1;
        size_t p2 = line.find(':', p1);
        if (p2 == std::string::npos) continue;
        int ln = std::atoi(line.substr(p1, p2 - p1).c_str());
        if (ln <= 0) continue;
        if (line.find("error:") != std::string::npos || line.find("fatal error:") != std::string::npos) {
            outLine = ln;
            size_t ep = line.find("error:");
            outMsg = utf8ToWide(ep != std::string::npos ? line.substr(ep) : line);
            return;
        }
    }
}

inline RunVerdict compileAndOptionallyRun(
    const CompilerInfo& comp,
    const fs::path& srcPath,
    const fs::path& workspaceDir,
    int presetIdx,
    bool runSample,
    const std::string& sampleInput,
    const std::string& sampleExpected,
    int timeLimitMs = 1500
) {
    RunVerdict v;
    if (!comp.found) {
        v.status = L"CE";
        v.compileLog = L"未检测到 g++ 编译器，请安装 MinGW-w64 或将其 bin 目录加入系统 PATH。";
        return v;
    }

    fs::path buildDir = workspaceDir / L".oide-build";
    std::error_code ec;
    fs::create_directories(buildDir, ec);
    v.exePath = buildDir / (srcPath.stem().wstring() + L".exe");

    const CompilePreset& p = PRESETS[std::max(0, std::min(PRESET_COUNT - 1, presetIdx))];
    std::wstring cmd = L"\"" + comp.path + L"\" \"" + srcPath.wstring() + L"\" -o \"" + v.exePath.wstring() + L"\" " + p.flags;

    ProcResult cr = runWin32Process(cmd, workspaceDir, "", 30000);
    v.compileMs = cr.elapsedMs;
    v.compiled = cr.started && cr.exitCode == 0;

    std::wostringstream log;
    log << L"> g++ \"" << srcPath.filename().wstring() << L"\" -o \"" << v.exePath.filename().wstring() << L"\" " << p.flags << L"\r\n";
    log << L"状态: " << (v.compiled ? L"编译成功" : L"编译失败") << L" (" << v.compileMs << L" ms";
    if (v.compiled && fs::exists(v.exePath, ec)) {
        log << L", " << (int)std::round((double)fs::file_size(v.exePath, ec) / 1024.0) << L" KB";
    }
    log << L")\r\n----------------------------------------\r\n";
    if (!cr.stderrStr.empty()) log << utf8ToWide(cr.stderrStr) << L"\r\n";
    if (!cr.stdoutStr.empty()) log << utf8ToWide(cr.stdoutStr) << L"\r\n";
    if (cr.stderrStr.empty() && cr.stdoutStr.empty() && v.compiled) {
        log << L"0 个错误，0 个警告。\r\n";
    }
    v.compileLog = log.str();

    if (!v.compiled) {
        v.status = L"CE";
        parseFirstGccErrorLine(cr.stderrStr, wideToUtf8(srcPath.filename().wstring()), v.firstErrorLine, v.firstErrorMsg);
        return v;
    }

    if (!runSample) {
        v.status = L"OK";
        return v;
    }

    ProcResult rr = runWin32Process(L"\"" + v.exePath.wstring() + L"\"", workspaceDir, sampleInput, timeLimitMs);
    v.runMs = rr.elapsedMs;
    std::string outUtf8 = rr.truncated ? (rr.stdoutStr + "\n... [输出超过 256KB 已截断]") : rr.stdoutStr;
    if (!rr.stderrStr.empty()) {
        if (!outUtf8.empty()) outUtf8 += "\n";
        outUtf8 += "[stderr]\n" + rr.stderrStr;
    }
    v.actual = utf8ToWide(outUtf8);

    if (rr.timedOut) {
        v.status = L"TLE";
    } else if (!rr.started || rr.exitCode != 0) {
        v.status = L"RE";
    } else if (!normalizeOIOutput(sampleExpected).empty()) {
        v.status = (normalizeOIOutput(rr.stdoutStr) == normalizeOIOutput(sampleExpected)) ? L"AC" : L"WA";
    } else {
        v.status = L"OK";
    }
    return v;
}

inline void launchExternalConsole(const fs::path& exePath, const fs::path& workspaceDir, const std::wstring& title) {
    std::wstring cmd = L"/c start \"OIDE - " + title + L"\" cmd.exe /c \"\"" + exePath.wstring() +
                       L"\" & echo. & echo -------------------------------- & echo [OIDE] 程序运行结束 (退出码: %ERRORLEVEL%) & pause & exit\"";
    ShellExecuteW(nullptr, L"open", L"cmd.exe", cmd.c_str(), workspaceDir.wstring().c_str(), SW_SHOWNORMAL);
}

struct StressResult {
    bool finished = false;
    bool foundHack = false;
    bool compileError = false;
    bool stoppedByUser = false;
    int passedCount = 0;
    int totalRounds = 0;
    std::wstring message;
    std::string hackInput;
    std::string bruteOutput;
    std::string stdOutput;
};

inline bool compileHelperForStress(const CompilerInfo& comp, const fs::path& src, const fs::path& exe, const fs::path& cwd, int presetIdx, std::wstring& errOut) {
    std::error_code ec;
    if (!fs::exists(src, ec)) {
        errOut = L"找不到文件: " + src.filename().wstring();
        return false;
    }
    const CompilePreset& p = PRESETS[std::max(0, std::min(PRESET_COUNT - 1, presetIdx))];
    std::wstring cmd = L"\"" + comp.path + L"\" \"" + src.wstring() + L"\" -o \"" + exe.wstring() + L"\" " + p.flags;
    ProcResult r = runWin32Process(cmd, cwd, "", 30000);
    if (!r.started || r.exitCode != 0) {
        errOut = L"编译失败 (" + src.filename().wstring() + L"):\r\n" + utf8ToWide(r.stderrStr);
        return false;
    }
    return true;
}

