#include "通用工具函数.h"
#include <cctype>
#include <cstdio>
#include <ctime>
#include <random>
#include <sstream>

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::string toLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string esc(const std::string& s) {
    std::string r;
    r.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '<': r += "&lt;"; break;
            case '>': r += "&gt;"; break;
            case '&': r += "&amp;"; break;
            case '"': r += "&quot;"; break;
            case '\'': r += "&#39;"; break;
            default: r += c; break;
        }
    }
    return r;
}

static int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string urlDecode(const std::string& s) {
    std::string r;
    r.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') {
            r.push_back(' ');
        } else if (s[i] == '%' && i + 2 < s.size()) {
            int hi = hexVal(s[i + 1]), lo = hexVal(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                r.push_back(static_cast<char>(hi * 16 + lo));
                i += 2;
            } else {
                r.push_back(s[i]);
            }
        } else {
            r.push_back(s[i]);
        }
    }
    return r;
}

std::string urlEncode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string r;
    r.reserve(s.size() * 2);
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            r.push_back(static_cast<char>(c));
        } else {
            r.push_back('%');
            r.push_back(hex[(c >> 4) & 0xF]);
            r.push_back(hex[c & 0xF]);
        }
    }
    return r;
}

std::map<std::string, std::string> parseFormBody(const std::string& s) {
    std::map<std::string, std::string> out;
    size_t i = 0;
    int count = 0;
    while (i < s.size() && count < 512) {
        size_t amp = s.find('&', i);
        std::string part = s.substr(i, amp == std::string::npos ? std::string::npos : amp - i);
        size_t eq = part.find('=');
        if (eq != std::string::npos) {
            out[urlDecode(part.substr(0, eq))] = urlDecode(part.substr(eq + 1));
            count++;
        }
        if (amp == std::string::npos) break;
        i = amp + 1;
    }
    return out;
}

std::vector<std::string> parseFormMulti(const std::string& s, const std::string& key) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < s.size()) {
        size_t amp = s.find('&', i);
        std::string part = s.substr(i, amp == std::string::npos ? std::string::npos : amp - i);
        size_t eq = part.find('=');
        if (eq != std::string::npos && urlDecode(part.substr(0, eq)) == key) {
            out.push_back(urlDecode(part.substr(eq + 1)));
        }
        if (amp == std::string::npos) break;
        i = amp + 1;
    }
    return out;
}

std::string parseCookie(const std::string& cookieHeader, const std::string& name) {
    size_t i = 0;
    while (i < cookieHeader.size()) {
        size_t semi = cookieHeader.find(';', i);
        std::string part = trim(cookieHeader.substr(i, semi == std::string::npos ? std::string::npos : semi - i));
        size_t eq = part.find('=');
        if (eq != std::string::npos && trim(part.substr(0, eq)) == name) {
            return trim(part.substr(eq + 1));
        }
        if (semi == std::string::npos) break;
        i = semi + 1;
    }
    return "";
}

std::string generateSessionToken() {
    std::random_device rd;
    std::mt19937_64 gen(rd());
    static const char* hex = "0123456789abcdef";
    std::string tok;
    tok.reserve(32);
    uint64_t a = gen(), b = gen();
    for (int i = 0; i < 16; ++i) tok.push_back(hex[(a >> (i * 4)) & 0xF]);
    for (int i = 0; i < 16; ++i) tok.push_back(hex[(b >> (i * 4)) & 0xF]);
    return tok;
}

std::string nowDateTime() {
    std::time_t t = std::time(nullptr);
    std::tm tmBuf{};
    localtime_s(&tmBuf, &t);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
                  tmBuf.tm_year + 1900, tmBuf.tm_mon + 1, tmBuf.tm_mday,
                  tmBuf.tm_hour, tmBuf.tm_min, tmBuf.tm_sec);
    return buf;
}

std::string nowDateCompact() {
    std::time_t t = std::time(nullptr);
    std::tm tmBuf{};
    localtime_s(&tmBuf, &t);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d%02d%02d",
                  tmBuf.tm_year + 1900, tmBuf.tm_mon + 1, tmBuf.tm_mday);
    return buf;
}

std::string csvEscape(const std::string& s) {
    std::string safe = s;
    bool needQuote = false;
    for (char c : safe) {
        if (c == ',' || c == '"' || c == '\n' || c == '\r') { needQuote = true; break; }
    }
    if (!needQuote) return safe;
    std::string out = "\"";
    for (char c : safe) {
        if (c == '"') out += "\"\"";
        else out.push_back(c);
    }
    out += "\"";
    return out;
}

bool daysFromToday(const std::string& ymd, int& outDays) {
    int y = 0, m = 0, d = 0;
    char d1 = 0, d2 = 0;
    std::istringstream iss(ymd);
    if (!(iss >> y >> d1 >> m >> d2 >> d) || d1 != '-' || d2 != '-') return false;
    if (y < 2000 || m < 1 || m > 12 || d < 1 || d > 31) return false;
    std::tm target{};
    target.tm_year = y - 1900;
    target.tm_mon = m - 1;
    target.tm_mday = d;
    target.tm_hour = 12;
    std::time_t tt = std::mktime(&target);
    if (tt == static_cast<std::time_t>(-1)) return false;
    std::time_t now = std::time(nullptr);
    std::tm cur{};
    localtime_s(&cur, &now);
    cur.tm_hour = 12; cur.tm_min = 0; cur.tm_sec = 0;
    std::time_t tn = std::mktime(&cur);
    outDays = static_cast<int>(std::difftime(tt, tn) / 86400.0);
    return true;
}
