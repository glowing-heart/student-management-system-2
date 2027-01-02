#include "HTTP协议解析.h"
#include "通用工具函数.h"
#include <cstdlib>
#include <sstream>

bool readHttpRequest(SOCKET sock, HttpRequest& out) {
    std::string raw;
    char buf[4096];
    size_t headerEnd = std::string::npos;
    size_t contentLen = 0;
    const size_t MAX_REQ = 2 * 1024 * 1024;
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
    if (qpos == std::string::npos) { out.path = target; }
    else { out.path = target.substr(0, qpos); out.query = target.substr(qpos + 1); }
    out.body = raw.substr(headerEnd + 4, contentLen);
    return !out.method.empty();
}

std::string serializeHttpResponse(const HttpResponse& resp) {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << resp.status << " " << resp.statusText << "\r\n"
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
    r.statusText = (status == 200) ? "OK" : (status == 404 ? "Not Found" : "Bad Request");
    r.body = html;
    return r;
}

HttpResponse makeRedirect(const std::string& location, const std::string& setCookie) {
    HttpResponse r;
    r.status = 302;
    r.statusText = "Found";
    r.extraHeaders.push_back("Location: " + location);
    if (!setCookie.empty()) r.extraHeaders.push_back("Set-Cookie: " + setCookie);
    return r;
}
