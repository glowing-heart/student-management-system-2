#pragma once
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <map>
#include <string>
#include <vector>

struct HttpRequest {
    std::string method;
    std::string path;
    std::string query;
    std::string clientIp = "127.0.0.1";
    std::map<std::string, std::string> headers;
    std::string body;
};

struct HttpResponse {
    int status = 200;
    std::string statusText = "OK";
    std::string contentType = "text/html; charset=utf-8";
    std::vector<std::string> extraHeaders;
    std::string body;
};

bool readHttpRequest(SOCKET sock, HttpRequest& out, int timeoutMs = 5000);
std::string serializeHttpResponse(const HttpResponse& resp);
HttpResponse makeHtml(const std::string& html, int status = 200);
HttpResponse makeJson(const std::string& jsonBody, int status = 200);
HttpResponse makeErrorPage(int status, const std::string& message);
HttpResponse makeRedirect(const std::string& location, const std::string& setCookie = "");
