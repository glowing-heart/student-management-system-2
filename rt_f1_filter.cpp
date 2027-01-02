#include "业务路由分发.h"
#include "数据模型定义.h"
#include "文本数据库存储.h"
#include "通用工具函数.h"
#include "表单数据校验.h"
#include "网页界面渲染.h"
#include <cstdlib>

HttpResponse handleRequest(const HttpRequest& req) {
    std::lock_guard<std::mutex> lk(g_mu);
    auto qs = parseFormBody(req.query);

    if (req.path == "/login") {
        if (req.method == "POST") {
            auto fm = parseFormBody(req.body);
            std::string u = trim(fm["username"]), p = fm["password"];
            for (const auto& r : g_tables["admins"].rows) {
                if (r.size() > 2 && r[1] == u && r[2] == p) {
                    std::string sid = generateSessionToken();
                    g_sessions[sid] = u;
                    return makeRedirect("/", "SID=" + sid + "; Path=/; HttpOnly");
                }
            }
            return makeHtml(renderLoginPage("用户名或密码错误"));
        }
        return makeHtml(renderLoginPage(""));
    }

    std::string cookieHdr;
    auto ckIt = req.headers.find("cookie");
    if (ckIt != req.headers.end()) cookieHdr = ckIt->second;
    std::string sid = parseCookie(cookieHdr, "SID");
    auto sesIt = g_sessions.find(sid);
    if (sesIt == g_sessions.end()) {
        return makeRedirect("/login");
    }
    std::string user = sesIt->second;

    if (req.path == "/logout") {
        g_sessions.erase(sid);
        return makeRedirect("/login", "SID=; Path=/; Max-Age=0; HttpOnly");
    }

    if (req.path == "/") {
        return makeHtml(renderDashboardLocked(user));
    }
    if (req.path == "/profile") {
        if (req.method == "POST") {
            auto fm = parseFormBody(req.body);
            std::string oldP = fm["old_pwd"], newP = fm["new_pwd"], newP2 = fm["new_pwd2"];
            if (newP.size() < 3) return makeHtml(renderProfilePage(user, "新密码至少 3 位", true));
            if (newP != newP2) return makeHtml(renderProfilePage(user, "两次输入的新密码不一致", true));
            for (auto& r : g_tables["admins"].rows) {
                if (r.size() > 2 && r[1] == user) {
                    if (r[2] != oldP) return makeHtml(renderProfilePage(user, "原密码不正确", true));
                    r[2] = newP;
                    saveLocked();
                    // 改密后清理旧会话强制重新登录
                    for (auto it = g_sessions.begin(); it != g_sessions.end(); ) {
                        if (it->second == user) it = g_sessions.erase(it);
                        else ++it;
                    }
                    return makeRedirect("/login", "SID=; Path=/; Max-Age=0; HttpOnly");
                }
            }
        }
        return makeHtml(renderProfilePage(user, "", false));
    }

    if (req.path == "/list") {
        const TableMeta* m = findMeta(qs["t"]);
        if (!m) m = &getMetas()[1];
        RowFilter flt{qs["kw"], qs["cls"], qs["gender"]};
        int page = qs["page"].empty() ? 1 : std::atoi(qs["page"].c_str());
        int ps = qs["ps"].empty() ? 10 : std::atoi(qs["ps"].c_str());
        int sortCol = qs["sort"].empty() ? -1 : std::atoi(qs["sort"].c_str());
        return makeHtml(renderListLocked(user, *m, flt, page, ps, sortCol, qs["dir"], ""));
    }

    if (req.path == "/add") {
        const TableMeta* m = findMeta(qs["t"]);
        if (!m) return makeRedirect("/");
        std::string editId = qs["id"];
        std::vector<std::string> vals(m->fields.size(), "");
        if (!editId.empty()) {
            for (const auto& r : g_tables[m->key].rows) {
                if (r[0] == editId) {
                    for (size_t i = 0; i < m->fields.size() && i + 1 < r.size(); ++i) vals[i] = r[i + 1];
                    break;
                }
            }
        }
        return makeHtml(renderFormLocked(user, *m, editId, vals, ""));
    }

    if (req.method == "POST" && req.path == "/save") {
        auto fm = parseFormBody(req.body);
        const TableMeta* m = findMeta(fm["t"]);
        if (!m) return makeRedirect("/");
        std::string editId = trim(fm["id"]);
        std::vector<std::string> vals;
        for (size_t i = 0; i < m->fields.size(); ++i) vals.push_back(trim(fm["f" + std::to_string(i)]));

        std::string err = validateRecordLocked(*m, editId, vals);
        if (!err.empty()) {
            return makeHtml(renderFormLocked(user, *m, editId, vals, err));
        }

        Table& tb = g_tables[m->key];
        if (editId.empty()) {
            std::vector<std::string> row;
            row.push_back(std::to_string(tb.nextId++));
            row.insert(row.end(), vals.begin(), vals.end());
            tb.rows.push_back(row);
            saveLocked();
        } else {
            for (auto& r : tb.rows) {
                if (r[0] == editId) {
                    for (size_t i = 0; i < vals.size(); ++i) {
                        if (m->key == "admins" && i == 1 && vals[i].empty()) continue;
                        if (i + 1 < r.size()) r[i + 1] = vals[i];
                    }
                    saveLocked();
                    break;
                }
            }
        }
        return makeRedirect("/list?t=" + m->key);
    }

    if (req.path == "/del") {
        std::string tkey = qs["t"], id = qs["id"];
        auto& rows = g_tables[tkey].rows;
        for (size_t i = 0; i < rows.size(); ++i) {
            if (rows[i][0] == id) {
                rows.erase(rows.begin() + i);
                saveLocked();
                break;
            }
        }
        return makeRedirect("/list?t=" + tkey);
    }

    if (req.path == "/export") {
        const TableMeta* m = findMeta(qs["t"]);
        if (!m) return makeRedirect("/");
        RowFilter flt{qs["kw"], qs["cls"], qs["gender"]};
        int sortCol = qs["sort"].empty() ? -1 : std::atoi(qs["sort"].c_str());
        HttpResponse resp;
        resp.contentType = "text/csv; charset=utf-8";
        resp.extraHeaders.push_back("Content-Disposition: attachment; filename=\"" + m->key + ".csv\"");
        resp.body = renderCsvLocked(*m, flt, sortCol, qs["dir"]);
        return resp;
    }

    return makeHtml("<h1>404 Not Found</h1>", 404);
}
