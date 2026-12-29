#pragma once
#include "应用上下文容器.h"
#include "HTTP协议解析.h"

class Router {
public:
    explicit Router(AppContext& ctx, size_t poolWorkers = 8);
    HttpResponse dispatch(const HttpRequest& req);
    void setQueueDepthProvider(size_t (*fn)()) { queueDepthFn_ = fn; }

private:
    HttpResponse routeLocked(const HttpRequest& req);
    void applySecurityHeaders(HttpResponse& resp) const;

    AppContext& ctx_;
    size_t poolWorkers_;
    size_t (*queueDepthFn_)() = nullptr;
};
