#include "HTTP协议解析.h"
#include "通用工具函数.h"
#include <cstdlib>
#include <sstream>

bool readHttpRequest(SOCKET sock, HttpRequest& out, int timeoutMs) {
    DWORD tv = static_cast<DWORD>(timeoutMs > 0 ? timeoutMs : 5000);
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
    std::string raw;
    char buf[4096];
    size_t headerEnd = std::string::npos;
    size_t contentLen = 0;
    const size_t MAX_REQ = 4 * 1024 * 1024;
    while (raw.size() < MAX_REQ) {
        int n = recv(sock, buf, sizeof(buf), 0);
        if (n <= 0) break;
        raw.append(buf, n);
        if (headerEnd == std::string::npos) {
            headerEnd = raw.find("\r\n\r\n");
            if (headerEnd != std::string::npos) {
                std::istringstream hs(raw.substr(0, headerEnd));
                std::string line;
                std::getline(hs, line);
                while (std::getline(hs, line)) {
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    size_t col = line.find(':');
                    if (col != std::string::npos) {
                        std::string k = toLower(trim(line.substr(0, col)));
                        std::string val = trim(line.substr(col + 1));
                        out.headers[k] = val;
                        if (k == "content-length") contentLen = static_cast<size_t>(std::strtoull(val.c_str(), nullptr, 10));
                    }
                }
            }
        }
        if (headerEnd != std::string::npos && raw.size() >= headerEnd + 4 + contentLen) break;
    }
    if (headerEnd == std::string::npos) return false;
    size_t lineEnd = raw.find("\r\n");
    std::istringstream rl(raw.substr(0, lineEnd));
    std::string target;
    rl >> out.method >> target;
    size_t qpos = target.find('?');
    if (qpos == std::string::npos) out.path = target;
    else { out.path = target.substr(0, qpos); out.query = target.substr(qpos + 1); }
    out.body = raw.substr(headerEnd + 4, contentLen);
    return !out.method.empty();
}

static std::string statusPhrase(int status) {
    switch (status) {
        case 200: return "OK";
        case 302: return "Found";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 413: return "Payload Too Large";
        default: return "Internal Server Error";
    }
}

std::string serializeHttpResponse(const HttpResponse& resp) {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << resp.status << " " << (resp.statusText.empty() ? statusPhrase(resp.status) : resp.statusText) << "\r\n"
        << "Content-Type: " << resp.contentType << "\r\n"
        << "Content-Length: " << resp.body.size() << "\r\n"
        << "Connection: close\r\n";
    for (const auto& h : resp.extraHeaders) oss << h << "\r\n";
    oss << "\r\n" << resp.body;
    return oss.str();
}

HttpResponse makeHtml(const std::string& html, int status) {
    HttpResponse r;
    r.status = status;
    r.statusText = statusPhrase(status);
    r.body = html;
    return r;
}

HttpResponse makeJson(const std::string& jsonBody, int status) {
    HttpResponse r;
    r.status = status;
    r.statusText = statusPhrase(status);
    r.contentType = "application/json; charset=utf-8";
    r.body = jsonBody;
    return r;
}

HttpResponse makeErrorPage(int status, const std::string& message) {
    std::ostringstream h;
    h << "<!DOCTYPE html><html lang='zh-CN'><head><meta charset='utf-8'><title>" << status
      << "</title></head><body style='font-family:system-ui;padding:40px'><h2>HTTP " << status
      << " - " << statusPhrase(status) << "</h2><p>" << esc(message)
      << "</p><p><a href='/'>返回首页</a></p></body></html>";
    return makeHtml(h.str(), status);
}

HttpResponse makeRedirect(const std::string& location, const std::string& setCookie) {
    HttpResponse r;
    r.status = 302;
    r.statusText = "Found";
    r.extraHeaders.push_back("Location: " + location);
    if (!setCookie.empty()) r.extraHeaders.push_back("Set-Cookie: " + setCookie);
    return r;
}
