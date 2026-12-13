#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "runner.hpp"

namespace fs = std::filesystem;

struct AiConfig {
    std::wstring url   = L"https://api.deepseek.com/chat/completions";
    std::wstring apiKey;
    std::wstring model = L"deepseek-chat";
};

inline AiConfig loadAiConfig(const fs::path& exeDir) {
    AiConfig cfg;
    std::string raw = readFileUtf8(exeDir / L".oide-ai.cfg");
    if (raw.empty()) return cfg;
    std::istringstream iss(raw);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        std::string v = line.substr(eq + 1);
        if (k == "url" && !v.empty()) cfg.url = utf8ToWide(v);
        else if (k == "key") cfg.apiKey = utf8ToWide(v);
        else if (k == "model" && !v.empty()) cfg.model = utf8ToWide(v);
    }
    return cfg;
}

inline void saveAiConfig(const fs::path& exeDir, const AiConfig& cfg) {
    std::ostringstream oss;
    oss << "url=" << wideToUtf8(cfg.url) << "\n"
        << "key=" << wideToUtf8(cfg.apiKey) << "\n"
        << "model=" << wideToUtf8(cfg.model) << "\n";
    writeFileUtf8(exeDir / L".oide-ai.cfg", oss.str());
}

namespace ai_detail {
inline std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    out.push_back('"');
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
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back((char)c);
                }
        }
    }
    out.push_back('"');
    return out;
}

inline void appendUtf8Cp(std::string& out, uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back((char)cp);
    } else if (cp <= 0x7FF) {
        out.push_back((char)(0xC0 | (cp >> 6)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back((char)(0xE0 | (cp >> 12)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else {
        out.push_back((char)(0xF0 | (cp >> 18)));
        out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
}

inline uint32_t parseHex4(const std::string& s, size_t pos) {
    uint32_t v = 0;
    for (size_t k = 0; k < 4 && pos + k < s.size(); ++k) {
        char c = s[pos + k];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= (c - '0');
        else if (c >= 'a' && c <= 'f') v |= (c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (c - 'A' + 10);
    }
    return v;
}

// 从 JSON 响应中提取指定字符串字段的值（支持转义与 \uXXXX）
inline bool extractJsonStringField(const std::string& json, const std::string& key, std::string& outVal) {
    std::string needle = "\"" + key + "\"";
    size_t pos = 0;
    while ((pos = json.find(needle, pos)) != std::string::npos) {
        size_t i = pos + needle.size();
        while (i < json.size() && (json[i] == ' ' || json[i] == '\t' || json[i] == '\r' || json[i] == '\n')) ++i;
        if (i >= json.size() || json[i] != ':') { pos += needle.size(); continue; }
        ++i;
        while (i < json.size() && (json[i] == ' ' || json[i] == '\t' || json[i] == '\r' || json[i] == '\n')) ++i;
        if (i >= json.size() || json[i] != '"') { pos += needle.size(); continue; }
        ++i;
        std::string res;
        while (i < json.size()) {
            char c = json[i++];
            if (c == '"') {
                outVal = std::move(res);
                return true;
            }
            if (c == '\\' && i < json.size()) {
                char e = json[i++];
                switch (e) {
                    case '"': res.push_back('"'); break;
                    case '\\': res.push_back('\\'); break;
                    case '/': res.push_back('/'); break;
                    case 'b': res.push_back('\b'); break;
                    case 'f': res.push_back('\f'); break;
                    case 'n': res.push_back('\n'); break;
                    case 'r': res.push_back('\r'); break;
                    case 't': res.push_back('\t'); break;
                    case 'u': {
                        if (i + 4 <= json.size()) {
                            uint32_t cp = parseHex4(json, i);
                            i += 4;
                            if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= json.size() && json[i] == '\\' && json[i + 1] == 'u') {
                                uint32_t lo = parseHex4(json, i + 2);
                                i += 6;
                                if (lo >= 0xDC00 && lo <= 0xDFFF) {
                                    cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
                                }
                            }
                            appendUtf8Cp(res, cp);
                        }
                        break;
                    }
                    default: res.push_back(e); break;
                }
            } else {
                res.push_back(c);
            }
        }
        return false;
    }
    return false;
}

inline std::wstring toWinNewlines(const std::string& utf8) {
    std::string out;
    out.reserve(utf8.size() + 64);
    for (size_t i = 0; i < utf8.size(); ++i) {
        if (utf8[i] == '\r') continue;
        if (utf8[i] == '\n') out += "\r\n";
        else out.push_back(utf8[i]);
    }
    return utf8ToWide(out);
}
} // namespace ai_detail

struct AiResponse {
    bool ok = false;
    std::wstring text;
};

inline AiResponse callOpenAiCompatibleApi(const AiConfig& cfg, const std::string& systemPrompt, const std::string& userPrompt) {
    AiResponse res;
    if (cfg.url.empty()) {
        res.text = L"请先点击「⚙ 配置 API」填写接口地址与 API Key。";
        return res;
    }
    if (cfg.apiKey.empty() && cfg.url.find(L"127.0.0.1") == std::wstring::npos && cfg.url.find(L"localhost") == std::wstring::npos) {
        res.text = L"尚未填写 API Key。\r\n请点击上方「⚙ 配置 API」填入你的 DeepSeek（或其他 OpenAI 兼容服务）API Key。";
        return res;
    }

    URL_COMPONENTSW uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t hostBuf[256]{};
    wchar_t pathBuf[1024]{};
    uc.lpszHostName = hostBuf;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = pathBuf;
    uc.dwUrlPathLength = 1024;

    if (!WinHttpCrackUrl(cfg.url.c_str(), (DWORD)cfg.url.size(), 0, &uc)) {
        res.text = L"API 地址格式无效，示例：\r\nhttps://api.deepseek.com/chat/completions";
        return res;
    }

    std::string payload =
        std::string("{\"model\":") + ai_detail::jsonEscape(wideToUtf8(cfg.model)) +
        ",\"temperature\":0.3,\"stream\":false,\"messages\":[" +
        "{\"role\":\"system\",\"content\":" + ai_detail::jsonEscape(systemPrompt) + "}," +
        "{\"role\":\"user\",\"content\":" + ai_detail::jsonEscape(userPrompt) + "}]}";

    HINTERNET hSession = WinHttpOpen(L"OIDE-Native/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        res.text = L"初始化 WinHTTP 失败。";
        return res;
    }
    WinHttpSetTimeouts(hSession, 15000, 15000, 15000, 90000);

    HINTERNET hConnect = WinHttpConnect(hSession, hostBuf, uc.nPort, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        res.text = L"无法连接到服务器：" + std::wstring(hostBuf);
        return res;
    }

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hReq = WinHttpOpenRequest(hConnect, L"POST", pathBuf, nullptr,
                                        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hReq) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        res.text = L"创建 HTTP 请求失败。";
        return res;
    }

    std::wstring headers = L"Content-Type: application/json\r\n";
    if (!cfg.apiKey.empty()) {
        headers += L"Authorization: Bearer " + cfg.apiKey + L"\r\n";
    }

    BOOL sent = WinHttpSendRequest(hReq, headers.c_str(), (DWORD)headers.size(),
                                   (LPVOID)payload.data(), (DWORD)payload.size(), (DWORD)payload.size(), 0);
    if (!sent || !WinHttpReceiveResponse(hReq, nullptr)) {
        DWORD err = GetLastError();
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        res.text = L"网络请求失败（WinHTTP 错误码: " + std::to_wstring(err) + L"），请检查网络连接或 API 地址。";
        return res;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);

    std::string respBody;
    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
        std::string chunk(avail, '\0');
        DWORD readBytes = 0;
        if (WinHttpReadData(hReq, &chunk[0], avail, &readBytes) && readBytes > 0) {
            respBody.append(chunk.data(), readBytes);
        } else {
            break;
        }
    }

    WinHttpCloseHandle(hReq);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    if (statusCode < 200 || statusCode >= 300) {
        std::string errMsg;
        if (ai_detail::extractJsonStringField(respBody, "message", errMsg)) {
            res.text = L"API 返回错误 (" + std::to_wstring(statusCode) + L")：\r\n" + ai_detail::toWinNewlines(errMsg);
        } else {
            res.text = L"API 返回 HTTP " + std::to_wstring(statusCode) + L"：\r\n" + ai_detail::toWinNewlines(respBody.substr(0, 600));
        }
        return res;
    }

    std::string reasoning, content;
    ai_detail::extractJsonStringField(respBody, "reasoning_content", reasoning);
    if (ai_detail::extractJsonStringField(respBody, "content", content)) {
        res.ok = true;
        if (!reasoning.empty()) {
            res.text = L"【思考过程】\r\n" + ai_detail::toWinNewlines(reasoning) +
                       L"\r\n\r\n【AI 分析与建议】\r\n" + ai_detail::toWinNewlines(content);
        } else {
            res.text = ai_detail::toWinNewlines(content);
        }
        return res;
    }

    res.text = L"未能解析 AI 返回内容，原始响应：\r\n" + ai_detail::toWinNewlines(respBody.substr(0, 600));
    return res;
}
