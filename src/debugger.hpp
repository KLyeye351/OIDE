#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <atomic>
#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "runner.hpp"

namespace fs = std::filesystem;

constexpr UINT WM_APP_DEBUG_UPDATE = WM_APP + 105;

struct DebugSnapshot {
    bool active = false;
    bool paused = false;
    bool crashed = false;
    int currentLine = -1;
    std::wstring funcName;
    std::wstring statusMsg;
    std::wstring varsText;
    std::wstring stackAndOutText;
};

inline fs::path detectGdb(const fs::path& exeDir, const CompilerInfo& comp) {
    std::vector<fs::path> candidates;
    candidates.push_back(exeDir / L"mingw64" / L"bin" / L"gdb.exe");
    if (comp.found && !comp.path.empty()) {
        fs::path cp(comp.path);
        if (cp.has_parent_path()) candidates.push_back(cp.parent_path() / L"gdb.exe");
    }
    candidates.push_back(L"D:\\mingw64\\bin\\gdb.exe");
    candidates.push_back(L"C:\\mingw64\\bin\\gdb.exe");
    candidates.push_back(L"C:\\msys64\\mingw64\\bin\\gdb.exe");
    candidates.push_back(L"C:\\Program Files (x86)\\Dev-Cpp\\MinGW64\\bin\\gdb.exe");

    std::error_code ec;
    for (const auto& c : candidates) {
        if (fs::exists(c, ec)) return c;
    }
    // 尝试 PATH 中的 gdb
    ProcResult r = runWin32Process(L"gdb --version", exeDir, "", 3000);
    if (r.started && r.exitCode == 0) return L"gdb";
    return {};
}

namespace gdb_detail {
inline std::string unescapeMi(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\\' && i + 1 < raw.size()) {
            char c = raw[++i];
            switch (c) {
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                default: out.push_back(c); break;
            }
        } else {
            out.push_back(raw[i]);
        }
    }
    return out;
}

inline bool extractMiField(const std::string& line, const std::string& key, std::string& out, size_t startPos = 0) {
    std::string needle = key + "=\"";
    size_t p = line.find(needle, startPos);
    if (p == std::string::npos) return false;
    size_t i = p + needle.size();
    std::string raw;
    while (i < line.size()) {
        if (line[i] == '\\' && i + 1 < line.size()) {
            raw.push_back(line[i]);
            raw.push_back(line[i + 1]);
            i += 2;
            continue;
        }
        if (line[i] == '"') {
            out = unescapeMi(raw);
            return true;
        }
        raw.push_back(line[i++]);
    }
    return false;
}

// 解析 MI2 变量列表：{name="a",type="int",value="7"}
inline std::vector<std::string> parseMiVariables(const std::string& line) {
    std::vector<std::string> items;
    size_t pos = line.find("variables=[");
    if (pos == std::string::npos) return items;
    pos += 11;
    while (pos < line.size()) {
        size_t ob = line.find('{', pos);
        if (ob == std::string::npos) break;
        // 寻找配对 '}'（跳过引号内字符）
        size_t cb = ob + 1;
        bool inQ = false;
        int depth = 1;
        while (cb < line.size() && depth > 0) {
            if (line[cb] == '\\' && inQ && cb + 1 < line.size()) { cb += 2; continue; }
            if (line[cb] == '"') inQ = !inQ;
            else if (!inQ) {
                if (line[cb] == '{') depth++;
                else if (line[cb] == '}') depth--;
            }
            cb++;
        }
        std::string entry = line.substr(ob, cb - ob);
        std::string name, type, val;
        extractMiField(entry, "name", name);
        extractMiField(entry, "type", type);
        bool hasVal = extractMiField(entry, "value", val);
        if (!name.empty()) {
            std::string formatted = name;
            if (!type.empty()) formatted += " (" + type + ")";
            formatted += " = " + (hasVal ? val : "{...}");
            items.push_back(formatted);
        }
        pos = cb;
    }
    return items;
}

// 解析 MI2 调用栈：frame={level="0",...,func="main",...,line="10"}
inline std::vector<std::string> parseMiFrames(const std::string& line) {
    std::vector<std::string> frames;
    size_t pos = line.find("stack=[");
    if (pos == std::string::npos) return frames;
    pos += 7;
    while (pos < line.size()) {
        size_t fb = line.find("frame={", pos);
        if (fb == std::string::npos) break;
        size_t ob = fb + 6;
        size_t cb = ob + 1;
        bool inQ = false;
        int depth = 1;
        while (cb < line.size() && depth > 0) {
            if (line[cb] == '\\' && inQ && cb + 1 < line.size()) { cb += 2; continue; }
            if (line[cb] == '"') inQ = !inQ;
            else if (!inQ) {
                if (line[cb] == '{') depth++;
                else if (line[cb] == '}') depth--;
            }
            cb++;
        }
        std::string entry = line.substr(ob, cb - ob);
        std::string lvl, func, fl, ln;
        extractMiField(entry, "level", lvl);
        extractMiField(entry, "func", func);
        extractMiField(entry, "file", fl);
        extractMiField(entry, "line", ln);
        if (!func.empty()) {
            std::string s = "#" + lvl + "  " + func + "()";
            if (!fl.empty() && !ln.empty()) {
                fs::path fp = fs::path(utf8ToWide(fl));
                s += "  @ " + wideToUtf8(fp.filename().wstring()) + ":" + ln;
            }
            frames.push_back(s);
        }
        pos = cb;
    }
    return frames;
}

inline std::wstring toWinCrLf(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 32);
    for (char c : s) {
        if (c == '\r') continue;
        if (c == '\n') out += "\r\n";
        else out.push_back(c);
    }
    return utf8ToWide(out);
}
} // namespace gdb_detail

class GdbSession {
public:
    ~GdbSession() { stop(); }

    bool isRunning() const { return m_active.load(); }
    bool isPaused() const { return m_paused.load(); }

    bool start(
        HWND notifyHwnd,
        const fs::path& gdbPath,
        const fs::path& exePath,
        const fs::path& srcPath,
        const fs::path& workspaceDir,
        const std::set<int>& breakpoints,
        const std::string& sampleInput,
        const std::vector<std::string>& watches
    ) {
        stop();

        m_hwnd = notifyHwnd;
        m_srcName = wideToUtf8(srcPath.filename().wstring());
        m_workspaceDir = workspaceDir;
        {
            std::lock_guard<std::mutex> lk(m_mtx);
            m_watches = watches;
            m_bpNumByLine.clear();
        }

        fs::path buildDir = workspaceDir / L".oide-build";
        std::error_code ec;
        fs::create_directories(buildDir, ec);
        m_inFile = buildDir / L".oide-debug-in.txt";
        m_outFile = buildDir / L".oide-debug-out.txt";
        writeFileUtf8(m_inFile, sampleInput);
        writeFileUtf8(m_outFile, "");

        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;

        HANDLE inR = nullptr, inW = nullptr;
        HANDLE outR = nullptr, outW = nullptr;
        if (!CreatePipe(&inR, &inW, &sa, 0) || !CreatePipe(&outR, &outW, &sa, 0)) {
            return false;
        }
        SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(outR, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdInput = inR;
        si.hStdOutput = outW;
        si.hStdError = outW;

        // 若存在随 MinGW 附带的 lib\python3.9，自动配置 PYTHONHOME 避免无环境或他版本 Python 冲突
        fs::path gdbRoot = gdbPath.has_parent_path() ? gdbPath.parent_path().parent_path() : fs::path();
        if (!gdbRoot.empty() && fs::exists(gdbRoot / L"lib" / L"python3.9", ec)) {
            SetEnvironmentVariableW(L"PYTHONHOME", gdbRoot.wstring().c_str());
            SetEnvironmentVariableW(L"PYTHONPATH", nullptr);
        }

        std::wstring cmd = L"\"" + gdbPath.wstring() + L"\" -q --interpreter=mi2 \"" +
                           exePath.wstring() + L"\" -cd \"" + workspaceDir.wstring() + L"\"";

        PROCESS_INFORMATION pi{};
        BOOL ok = CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                                 workspaceDir.wstring().c_str(), &si, &pi);
        CloseHandle(inR);
        CloseHandle(outW);

        if (!ok) {
            CloseHandle(inW);
            CloseHandle(outR);
            return false;
        }

        m_hProc = pi.hProcess;
        m_hThread = pi.hThread;
        m_hInW = inW;
        m_hOutR = outR;
        m_active.store(true);
        m_paused.store(false);
        m_stopping.store(false);

        m_initBps = breakpoints;
        m_hReader = CreateThread(nullptr, 0, &GdbSession::readerEntry, this, 0, nullptr);
        return true;
    }

    void sendCommand(const std::string& cmd) {
        std::lock_guard<std::mutex> lk(m_writeMtx);
        if (!m_hInW || !m_active.load()) return;
        std::string line = cmd + "\n";
        DWORD w = 0;
        WriteFile(m_hInW, line.data(), (DWORD)line.size(), &w, nullptr);
    }

    void stepOver() {
        if (!m_active.load() || !m_paused.load()) return;
        m_paused.store(false);
        sendCommand("-exec-next");
    }

    void stepInto() {
        if (!m_active.load() || !m_paused.load()) return;
        m_paused.store(false);
        sendCommand("-exec-step");
    }

    void stepOut() {
        if (!m_active.load() || !m_paused.load()) return;
        m_paused.store(false);
        sendCommand("-exec-finish");
    }

    void continueRun() {
        if (!m_active.load() || !m_paused.load()) return;
        m_paused.store(false);
        sendCommand("-exec-continue");
    }

    void setWatchesAndRefresh(const std::vector<std::string>& watches) {
        {
            std::lock_guard<std::mutex> lk(m_mtx);
            m_watches = watches;
        }
        if (m_active.load() && m_paused.load()) {
            requestInspection();
        }
    }

    void syncBreakpointLive(int line, bool add) {
        if (!m_active.load() || !m_paused.load()) return;
        if (add) {
            sendCommand("-break-insert \"" + m_srcName + ":" + std::to_string(line) + "\"");
        } else {
            int bpNo = -1;
            {
                std::lock_guard<std::mutex> lk(m_mtx);
                auto it = m_bpNumByLine.find(line);
                if (it != m_bpNumByLine.end()) {
                    bpNo = it->second;
                    m_bpNumByLine.erase(it);
                }
            }
            if (bpNo > 0) {
                sendCommand("-break-delete " + std::to_string(bpNo));
            }
        }
    }

    void stop() {
        m_stopping.store(true);
        if (m_hInW) {
            DWORD w = 0;
            const char* quit = "-gdb-exit\n";
            WriteFile(m_hInW, quit, (DWORD)strlen(quit), &w, nullptr);
            CloseHandle(m_hInW);
            m_hInW = nullptr;
        }
        if (m_hProc) {
            if (WaitForSingleObject(m_hProc, 600) == WAIT_TIMEOUT) {
                TerminateProcess(m_hProc, 0);
                WaitForSingleObject(m_hProc, 600);
            }
            CloseHandle(m_hProc);
            m_hProc = nullptr;
        }
        if (m_hThread) { CloseHandle(m_hThread); m_hThread = nullptr; }
        if (m_hOutR) { CloseHandle(m_hOutR); m_hOutR = nullptr; }
        if (m_hReader) {
            WaitForSingleObject(m_hReader, 1000);
            CloseHandle(m_hReader);
            m_hReader = nullptr;
        }
        m_active.store(false);
        m_paused.store(false);
    }

private:
    void requestInspection() {
        sendCommand("9001-stack-list-variables --simple-values");
        sendCommand("9002-stack-list-frames 0 12");
        std::vector<std::string> ws;
        {
            std::lock_guard<std::mutex> lk(m_mtx);
            ws = m_watches;
        }
        m_pendingWatchCount = (int)ws.size();
        m_watchResults.assign(ws.size(), "");
        m_watchExprs = ws;
        for (size_t i = 0; i < ws.size(); ++i) {
            int tok = 9100 + (int)i;
            sendCommand(std::to_string(tok) + "-data-evaluate-expression \"" + ws[i] + "\"");
        }
        // 用一个尾标命令触发最终 UI 快照推送
        sendCommand("9999-data-evaluate-expression 1");
    }

    void postSnapshot(const DebugSnapshot& snap) {
        if (!m_hwnd || m_stopping.load()) return;
        auto* copy = new DebugSnapshot(snap);
        PostMessageW(m_hwnd, WM_APP_DEBUG_UPDATE, 0, (LPARAM)copy);
    }

    static DWORD WINAPI readerEntry(LPVOID p) {
        ((GdbSession*)p)->readerLoop();
        return 0;
    }

    void readerLoop() {
        // 先下发初始化命令：限制大数组展开元素数、设断点并自动喂入样例输入运行
        sendCommand("-gdb-set print elements 40");
        sendCommand("-gdb-set print repeats 5");
        sendCommand("-gdb-set new-console off");
        if (m_initBps.empty()) {
            sendCommand("-break-insert -t main");
        } else {
            for (int ln : m_initBps) {
                sendCommand("-break-insert \"" + m_srcName + ":" + std::to_string(ln) + "\"");
            }
        }
        std::string inPath = wideToUtf8(m_inFile.wstring());
        std::string outPath = wideToUtf8(m_outFile.wstring());
        for (char& c : inPath) if (c == '\\') c = '/';
        for (char& c : outPath) if (c == '\\') c = '/';
        sendCommand("-interpreter-exec console \"run < \\\"" + inPath + "\\\" > \\\"" + outPath + "\\\"\"");

        std::string buf;
        char chunk[4096];
        DWORD n = 0;
        while (m_hOutR && ReadFile(m_hOutR, chunk, sizeof(chunk), &n, nullptr) && n > 0) {
            buf.append(chunk, n);
            size_t nl = 0;
            while ((nl = buf.find('\n')) != std::string::npos) {
                std::string line = buf.substr(0, nl);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                buf.erase(0, nl + 1);
                handleMiLine(line);
            }
        }

        m_active.store(false);
        m_paused.store(false);
        if (!m_stopping.load()) {
            DebugSnapshot endSnap;
            endSnap.active = false;
            endSnap.paused = false;
            endSnap.currentLine = -1;
            endSnap.statusMsg = m_lastExitMsg.empty() ? L"调试会话已结束" : m_lastExitMsg;
            std::string progOut = readFileUtf8(m_outFile);
            if (!progOut.empty()) {
                endSnap.stackAndOutText = L"【程序输出 (stdout)】\r\n" + gdb_detail::toWinCrLf(progOut);
            }
            postSnapshot(endSnap);
        }
    }

    void handleMiLine(const std::string& line) {
        if (line.empty()) return;

        // 记录断点号（支持运行时动态删断点）
        if (line.find("^done,bkpt={") == 0) {
            std::string numStr, lnStr;
            if (gdb_detail::extractMiField(line, "number", numStr) &&
                gdb_detail::extractMiField(line, "line", lnStr)) {
                int ln = std::atoi(lnStr.c_str());
                int no = std::atoi(numStr.c_str());
                if (ln > 0 && no > 0) {
                    std::lock_guard<std::mutex> lk(m_mtx);
                    m_bpNumByLine[ln] = no;
                }
            }
            return;
        }

        // 解析局部变量 (token 9001)
        if (line.rfind("9001^done", 0) == 0) {
            m_latestLocals = gdb_detail::parseMiVariables(line);
            return;
        }

        // 解析调用栈 (token 9002)
        if (line.rfind("9002^done", 0) == 0) {
            m_latestFrames = gdb_detail::parseMiFrames(line);
            return;
        }

        // 解析自定义监视表达式 (token 9100+i)
        if (line.size() > 5 && line.rfind("91", 0) == 0 && std::isdigit((unsigned char)line[2]) && std::isdigit((unsigned char)line[3])) {
            int tok = std::atoi(line.substr(0, 4).c_str());
            int idx = tok - 9100;
            if (idx >= 0 && idx < (int)m_watchResults.size()) {
                std::string val;
                if (line.find("^done") != std::string::npos && gdb_detail::extractMiField(line, "value", val)) {
                    m_watchResults[idx] = val;
                } else {
                    std::string errMsg;
                    gdb_detail::extractMiField(line, "msg", errMsg);
                    m_watchResults[idx] = errMsg.empty() ? "<不可用>" : ("<" + errMsg + ">");
                }
            }
            return;
        }

        // 尾标 9999：汇总变量、监视、调用栈与 stdout 推送到 UI
        if (line.rfind("9999^", 0) == 0) {
            DebugSnapshot snap = m_pendingSnap;
            std::ostringstream vars;
            if (!m_watchExprs.empty()) {
                vars << "【自定义监视】\n";
                for (size_t i = 0; i < m_watchExprs.size(); ++i) {
                    vars << "  " << m_watchExprs[i] << " = " << (i < m_watchResults.size() ? m_watchResults[i] : "") << "\n";
                }
                vars << "\n";
            }
            vars << "【局部变量】\n";
            if (m_latestLocals.empty()) {
                vars << "  (当前作用域无局部变量)\n";
            } else {
                for (const auto& v : m_latestLocals) vars << "  " << v << "\n";
            }
            snap.varsText = gdb_detail::toWinCrLf(vars.str());

            std::ostringstream stOut;
            stOut << "【调用栈】\n";
            if (m_latestFrames.empty()) stOut << "  (无)\n";
            else for (const auto& fr : m_latestFrames) stOut << "  " << fr << "\n";

            std::string progOut = readFileUtf8(m_outFile);
            stOut << "\n【程序当前输出 (stdout)】\n";
            stOut << (progOut.empty() ? "  (暂无输出或尚在缓冲区)" : progOut);
            snap.stackAndOutText = gdb_detail::toWinCrLf(stOut.str());

            postSnapshot(snap);
            return;
        }

        // 关键异步事件：*stopped
        if (line.rfind("*stopped", 0) == 0) {
            std::string reason, func, file, lnStr, sigName;
            gdb_detail::extractMiField(line, "reason", reason);
            gdb_detail::extractMiField(line, "func", func);
            gdb_detail::extractMiField(line, "file", file);
            gdb_detail::extractMiField(line, "line", lnStr);
            gdb_detail::extractMiField(line, "signal-name", sigName);

            if (reason == "exited-normally" || reason == "exited" || reason == "exited-signalled") {
                std::string exitCode;
                gdb_detail::extractMiField(line, "exit-code", exitCode);
                m_lastExitMsg = (reason == "exited-normally")
                    ? L"✓ 调试结束：程序正常退出 (返回值 0)"
                    : (L"调试结束：程序退出 (" + utf8ToWide(exitCode.empty() ? reason : exitCode) + L")");
                sendCommand("-gdb-exit");
                return;
            }

            m_paused.store(true);
            int ln = lnStr.empty() ? -1 : std::atoi(lnStr.c_str());
            bool inUserFile = (!file.empty() && file.find(m_srcName) != std::string::npos);

            m_pendingSnap = DebugSnapshot{};
            m_pendingSnap.active = true;
            m_pendingSnap.paused = true;
            m_pendingSnap.currentLine = inUserFile ? ln : -1;
            m_pendingSnap.funcName = utf8ToWide(func);

            if (reason == "signal-received") {
                m_pendingSnap.crashed = true;
                std::wstring hint = (sigName == "SIGSEGV") ? L"（数组越界 / 空指针）"
                                  : (sigName == "SIGFPE")  ? L"（除零 / 浮点异常）" : L"";
                m_pendingSnap.statusMsg = L"⚠ 崩溃信号 " + utf8ToWide(sigName) + hint +
                                          (ln > 0 ? (L" · 第 " + std::to_wstring(ln) + L" 行") : L"");
            } else if (!inUserFile) {
                m_pendingSnap.statusMsg = L"暂停于系统库 " + utf8ToWide(func) + L"() · 按 F5 继续或 Shift+F8 跳出";
            } else if (reason == "breakpoint-hit") {
                m_pendingSnap.statusMsg = L"● 命中断点 · " + utf8ToWide(func) + L"() 第 " + std::to_wstring(ln) + L" 行";
            } else {
                m_pendingSnap.statusMsg = L"▶ 暂停于 " + utf8ToWide(func) + L"() 第 " + std::to_wstring(ln) + L" 行";
            }

            requestInspection();
        }
    }

    HWND m_hwnd = nullptr;
    HANDLE m_hProc = nullptr;
    HANDLE m_hThread = nullptr;
    HANDLE m_hInW = nullptr;
    HANDLE m_hOutR = nullptr;
    HANDLE m_hReader = nullptr;

    std::atomic<bool> m_active{false};
    std::atomic<bool> m_paused{false};
    std::atomic<bool> m_stopping{false};
    std::mutex m_mtx;
    std::mutex m_writeMtx;

    std::string m_srcName;
    fs::path m_workspaceDir;
    fs::path m_inFile;
    fs::path m_outFile;
    std::set<int> m_initBps;
    std::map<int, int> m_bpNumByLine;

    std::vector<std::string> m_watches;
    std::vector<std::string> m_watchExprs;
    std::vector<std::string> m_watchResults;
    int m_pendingWatchCount = 0;

    std::vector<std::string> m_latestLocals;
    std::vector<std::string> m_latestFrames;
    DebugSnapshot m_pendingSnap;
    std::wstring m_lastExitMsg;
};
