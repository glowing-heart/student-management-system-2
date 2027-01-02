#include "业务路由分发.h"
#include "成绩统计与排名分析.h"
#include "开放JSON接口.h"
#include "SHA256密码加密.h"
#include "通用工具函数.h"
#include "表单数据校验.h"
#include "网页界面渲染.h"
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <sstream>

Router::Router(AppContext& ctx, size_t poolWorkers)
    : ctx_(ctx), poolWorkers_(poolWorkers) {}

void Router::applySecurityHeaders(HttpResponse& resp) const {
    resp.extraHeaders.push_back("X-Content-Type-Options: nosniff");
    resp.extraHeaders.push_back("X-Frame-Options: DENY");
    resp.extraHeaders.push_back("Referrer-Policy: same-origin");
    resp.extraHeaders.push_back("Content-Security-Policy: default-src 'self' 'unsafe-inline'");
}

HttpResponse Router::dispatch(const HttpRequest& req) {
    auto t0 = std::chrono::steady_clock::now();
    HttpResponse resp;
    {
        std::lock_guard<std::mutex> lk(ctx_.mu);
        resp = routeLocked(req);
    }
    applySecurityHeaders(resp);
    auto t1 = std::chrono::steady_clock::now();
    ctx_.totalRequests.fetch_add(1);
    ctx_.totalLatencyUs.fetch_add(static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count()));
    return resp;
}

HttpResponse Router::routeLocked(const HttpRequest& req) {
    ctx_.pruneExpiredSessionsLocked();
    auto qs = parseFormBody(req.query);

    if (req.path == "/api/v1/health") {
        return handleApiV1Locked(ctx_, req, qs);
    }

    if (req.path == "/login") {
        if (req.method == "POST") {
            auto fm = parseFormBody(req.body);
            std::string u = trim(fm["username"]), p = fm["password"];
            int remSec = 0;
            std::string lkKey = req.clientIp + ":" + u;
            if (ctx_.rateLimiter.isLocked(lkKey, remSec)) {
                return makeHtml(renderLoginPage("尝试次数过多，请 " + std::to_string(remSec) + " 秒后再试"));
            }
            for (auto& r : ctx_.tables["admins"].rows) {
                bool needUp = false;
                if (r.size() > 2 && r[1] == u && verifyPassword(p, r[2], needUp)) {
                    if (needUp) { r[2] = hashPasswordSalted(p); ctx_.saveLocked(); }
                    ctx_.rateLimiter.recordSuccess(req.clientIp + ":" + u);
                    std::string sid = generateSessionToken();
                    SessionInfo info;
                    info.user = u;
                    info.role = (r.size() > 3 && !r[3].empty()) ? r[3] : "superadmin";
                    info.csrfToken = generateSessionToken();
                    info.createdAt = std::time(nullptr);
                    info.lastActive = info.createdAt;
                    ctx_.sessions[sid] = info;
                    ctx_.auditLocked(u, "登录成功", std::string("Web后台登录") + " IP=" + req.clientIp);
                    return makeRedirect("/", "SID=" + sid + "; Path=/; HttpOnly; SameSite=Lax");
                }
            }
            ctx_.rateLimiter.recordFailure(req.clientIp + ":" + u);
            ctx_.auditLocked(u, "登录失败", std::string("用户名或密码错误") + " IP=" + req.clientIp);
            return makeHtml(renderLoginPage("用户名或密码错误"));
        }
        return makeHtml(renderLoginPage(""));
    }

    std::string cookieHdr;
    auto ckIt = req.headers.find("cookie");
    if (ckIt != req.headers.end()) cookieHdr = ckIt->second;
    std::string sid = parseCookie(cookieHdr, "SID");
    auto sesIt = ctx_.sessions.find(sid);
    if (sesIt == ctx_.sessions.end()) return makeRedirect("/login");
    sesIt->second.lastActive = std::time(nullptr);
    SessionInfo ses = sesIt->second;

    if (req.path == "/logout") {
        ctx_.auditLocked(ses.user, "退出登录", std::string("主动退出") + " IP=" + req.clientIp);
        ctx_.sessions.erase(sid);
        return makeRedirect("/login", "SID=; Path=/; Max-Age=0; HttpOnly");
    }

    if (req.method == "POST") {
        auto fmCheck = parseFormBody(req.body);
        if (fmCheck["_csrf"] != ses.csrfToken) {
            ctx_.auditLocked(ses.user, "CSRF拦截", req.path + " IP=" + req.clientIp);
            return makeErrorPage(403, "CSRF 校验失败，请刷新页面后重试");
        }
    }
    if (req.path.rfind("/api/v1/", 0) == 0) {
        return handleApiV1Locked(ctx_, req, qs);
    }

    if (req.path == "/") return makeHtml(renderDashboardLocked(ctx_, ses));
    if (req.path == "/stats") return makeHtml(renderStatsLocked(ctx_, ses));
    if (req.path == "/rank") return makeHtml(renderRankLocked(ctx_, ses, qs["cls"]));
    if (req.path == "/stu_detail") return makeHtml(renderStudentDetailLocked(ctx_, ses, qs["sid"]));
    if (req.path == "/alerts") return makeHtml(renderAlertsLocked(ctx_, ses));
    if (req.path == "/search") return makeHtml(renderGlobalSearchLocked(ctx_, ses, qs["q"]));
    if (req.path == "/api-docs") return makeHtml(renderApiDocsPage(ses));
    if (req.path == "/monitor") {
        size_t qd = queueDepthFn_ ? queueDepthFn_() : 0;
        return makeHtml(renderMonitorLocked(ctx_, ses, poolWorkers_, qd));
    }

    if (req.path == "/maintenance") {
        if (req.method == "POST") {
            if (!roleCanWrite(ses.role)) return makeErrorPage(403, "当前只读角色无权执行维护修复");
            int fixed = repairDatabaseLocked(ctx_);
            ctx_.auditLocked(ses.user, "数据修复", "自动修复 " + std::to_string(fixed) + " 项异常");
            return makeHtml(renderMaintenanceLocked(ctx_, ses, "体检修复完成，共处理 " + std::to_string(fixed) + " 项"));
        }
        return makeHtml(renderMaintenanceLocked(ctx_, ses, ""));
    }

    if (req.path == "/snapshots") {
        if (req.method == "POST") {
            auto fm = parseFormBody(req.body);
            int snapId = std::atoi(fm["snap_id"].c_str());
            if (ctx_.snapshots.restore(snapId, ctx_.tables)) {
                ctx_.saveLocked();
                ctx_.auditLocked(ses.user, "快照回滚", "恢复快照 #" + std::to_string(snapId));
                return makeHtml(renderSnapshotsLocked(ctx_, ses, "已成功回滚至快照 #" + std::to_string(snapId)));
            }
        }
        return makeHtml(renderSnapshotsLocked(ctx_, ses, ""));
    }

    if (req.path == "/import") {
        if (req.method == "POST") {
            if (!roleCanWrite(ses.role)) return makeErrorPage(403, "只读角色无权导入");
            auto fm = parseFormBody(req.body);
            const TableMeta* m = findMeta(fm["t"]);
            if (!m) return makeHtml(renderImportPage(ses, "未知目标表", true));
            std::istringstream iss(fm["csv_text"]);
            std::string line;
            int okCnt = 0, failCnt = 0;
            while (std::getline(iss, line)) {
                line = trim(line);
                if (line.empty()) continue;
                std::vector<std::string> cells;
                size_t st = 0;
                while (true) {
                    size_t comma = line.find(',', st);
                    if (comma == std::string::npos) { cells.push_back(trim(line.substr(st))); break; }
                    cells.push_back(trim(line.substr(st, comma - st)));
                    st = comma + 1;
                }
                if (cells.size() < m->fields.size() || !validateRecordLocked(ctx_, *m, "", cells).empty()) {
                    failCnt++;
                    continue;
                }
                Table& tb = ctx_.tables[m->key];
                std::vector<std::string> row;
                row.push_back(std::to_string(tb.nextId++));
                row.insert(row.end(), cells.begin(), cells.begin() + m->fields.size());
                tb.rows.push_back(row);
                okCnt++;
            }
            if (okCnt > 0) ctx_.saveLocked();
            ctx_.auditLocked(ses.user, "批量导入", m->title + " 成功=" + std::to_string(okCnt) + " 跳过=" + std::to_string(failCnt));
            return makeHtml(renderImportPage(ses, "导入完成：成功 " + std::to_string(okCnt) + " 条，校验跳过 " + std::to_string(failCnt) + " 条", false));
        }
        return makeHtml(renderImportPage(ses, "", false));
    }

    if (req.path == "/logs/export") {
        auto logs = ctx_.readAuditLogsLocked("", "", "", 2000);
        std::ostringstream csv;
        csv << "\xEF\xBB\xBF时间,用户,操作,详情\r\n";
        for (const auto& e : logs) {
            csv << csvEscape(e.time) << "," << csvEscape(e.user) << "," << csvEscape(e.action) << "," << csvEscape(e.detail) << "\r\n";
        }
        HttpResponse r;
        r.contentType = "text/csv; charset=utf-8";
        r.extraHeaders.push_back("Content-Disposition: attachment; filename=\"audit_logs.csv\"");
        r.body = csv.str();
        return r;
    }

    if (req.path == "/logs") return makeHtml(renderLogsLocked(ctx_, ses, qs["u"], qs["action"], qs["q"]));

    if (req.path == "/backup") {
        HttpResponse resp;
        resp.contentType = "application/octet-stream";
        resp.extraHeaders.push_back("Content-Disposition: attachment; filename=\"stu_backup_" + nowDateCompact() + ".db\"");
        resp.body = ctx_.storage->readRawSnapshot();
        ctx_.auditLocked(ses.user, "下载备份", "下载数据库副本");
        return resp;
    }

    if (req.path == "/profile") {
        if (req.method == "POST") {
            auto fm = parseFormBody(req.body);
            std::string oldP = fm["old_pwd"], newP = fm["new_pwd"], newP2 = fm["new_pwd2"];
            if (newP.size() < 3) return makeHtml(renderProfilePage(ses, "新密码至少 3 位", true));
            if (newP != newP2) return makeHtml(renderProfilePage(ses, "两次输入新密码不一致", true));
            for (auto& r : ctx_.tables["admins"].rows) {
                if (r.size() > 2 && r[1] == ses.user) {
                    bool nu = false;
                    if (!verifyPassword(oldP, r[2], nu)) return makeHtml(renderProfilePage(ses, "原密码不正确", true));
                    r[2] = hashPasswordSalted(newP);
                    ctx_.saveLocked();
                    ctx_.auditLocked(ses.user, "修改密码", "修改自身登录密码");
                    for (auto it = ctx_.sessions.begin(); it != ctx_.sessions.end(); ) {
                        if (it->second.user == ses.user) it = ctx_.sessions.erase(it);
                        else ++it;
                    }
                    return makeRedirect("/login", "SID=; Path=/; Max-Age=0; HttpOnly");
                }
            }
        }
        return makeHtml(renderProfilePage(ses, "", false));
    }

    if (req.path == "/list") {
        const TableMeta* m = findMeta(qs["t"]);
        if (!m) m = &getMetas()[1];
        RowFilter flt{qs["kw"], qs["cls"], qs["gender"], qs["min"], qs["max"]};
        int page = qs["page"].empty() ? 1 : std::atoi(qs["page"].c_str());
        int ps = qs["ps"].empty() ? 10 : std::atoi(qs["ps"].c_str());
        int sortCol = qs["sort"].empty() ? -1 : std::atoi(qs["sort"].c_str());
        return makeHtml(renderListLocked(ctx_, ses, *m, flt, page, ps, sortCol, qs["dir"], ""));
    }

    if (req.path == "/add") {
        const TableMeta* m = findMeta(qs["t"]);
        if (!m) return makeRedirect("/");
        if (!roleCanWrite(ses.role) || (m->key == "admins" && !roleCanManageAdmins(ses.role))) {
            return makeErrorPage(403, "当前角色无权新增或编辑该模块");
        }
        std::string editId = qs["id"];
        std::vector<std::string> vals(m->fields.size(), "");
        if (!editId.empty()) {
            for (const auto& r : ctx_.tables[m->key].rows) {
                if (r[0] == editId) {
                    for (size_t i = 0; i < m->fields.size() && i + 1 < r.size(); ++i) vals[i] = r[i + 1];
                    break;
                }
            }
        }
        return makeHtml(renderFormLocked(ctx_, ses, *m, editId, vals, ""));
    }

    if (req.method == "POST" && req.path == "/save") {
        auto fm = parseFormBody(req.body);
        const TableMeta* m = findMeta(fm["t"]);
        if (!m) return makeRedirect("/");
        if (!roleCanWrite(ses.role) || (m->key == "admins" && !roleCanManageAdmins(ses.role))) {
            return makeErrorPage(403, "当前角色无权保存修改");
        }
        std::string editId = trim(fm["id"]);
        std::vector<std::string> vals;
        for (size_t i = 0; i < m->fields.size(); ++i) vals.push_back(trim(fm["f" + std::to_string(i)]));
        std::string err = validateRecordLocked(ctx_, *m, editId, vals);
        if (!err.empty()) return makeHtml(renderFormLocked(ctx_, ses, *m, editId, vals, err));

        ctx_.snapshots.capture(ctx_.tables, "保存 " + m->title);
        Table& tb = ctx_.tables[m->key];
        if (editId.empty()) {
            std::vector<std::string> row;
            row.push_back(std::to_string(tb.nextId++));
            for (size_t i = 0; i < vals.size(); ++i) {
                row.push_back((m->key == "admins" && i == 1) ? (hashPasswordSalted(vals[i])) : vals[i]);
            }
            tb.rows.push_back(row);
            ctx_.saveLocked();
            ctx_.auditLocked(ses.user, "新增", m->title + " ID=" + row[0] + " IP=" + req.clientIp);
        } else {
            for (auto& r : tb.rows) {
                if (r[0] == editId) {
                    for (size_t i = 0; i < vals.size(); ++i) {
                        if (m->key == "admins" && i == 1 && vals[i].empty()) continue;
                        std::string nv = (m->key == "admins" && i == 1) ? (hashPasswordSalted(vals[i])) : vals[i];
                        if (i + 1 < r.size()) r[i + 1] = nv;
                        else r.push_back(nv);
                    }
                    ctx_.saveLocked();
                    ctx_.auditLocked(ses.user, "修改", m->title + " ID=" + editId + " IP=" + req.clientIp);
                    break;
                }
            }
        }
        return makeRedirect("/list?t=" + m->key);
    }

    if (req.method == "POST" && req.path == "/batch_del") {
        auto fm = parseFormBody(req.body);
        std::string tkey = fm["t"];
        if (!roleCanWrite(ses.role) || (tkey == "admins" && !roleCanManageAdmins(ses.role))) {
            return makeErrorPage(403, "当前角色无权批量删除");
        }
        auto ids = parseFormMulti(req.body, "ids");
        auto& rows = ctx_.tables[tkey].rows;
        int removed = 0;
        for (const auto& id : ids) {
            for (auto it = rows.begin(); it != rows.end(); ++it) {
                if ((*it)[0] == id) { rows.erase(it); removed++; break; }
            }
        }
        if (removed > 0) {
            ctx_.saveLocked();
            ctx_.auditLocked(ses.user, "批量删除", tkey + " 共 " + std::to_string(removed) + " 条");
        }
        return makeRedirect("/list?t=" + tkey);
    }

    if (req.path == "/del") {
        std::string tkey = qs["t"], id = qs["id"];
        if (!roleCanWrite(ses.role) || (tkey == "admins" && !roleCanManageAdmins(ses.role))) {
            return makeErrorPage(403, "当前角色无权删除");
        }
        auto& rows = ctx_.tables[tkey].rows;
        for (size_t i = 0; i < rows.size(); ++i) {
            if (rows[i][0] == id) {
                if (tkey == "classes" && rows[i].size() > 2) {
                    auto linked = listStudentNamesInClassLocked(ctx_, rows[i][2]);
                    if (!linked.empty()) {
                        std::string msg = "无法删除班级[" + rows[i][2] + "]，仍有 " + std::to_string(linked.size()) + " 名学生";
                        ctx_.auditLocked(ses.user, "删除阻止", msg);
                        const TableMeta* m = findMeta(tkey);
                        RowFilter emptyF;
                        return makeHtml(renderListLocked(ctx_, ses, *m, emptyF, 1, 10, -1, "", msg));
                    }
                }
                ctx_.snapshots.capture(ctx_.tables, "删除 " + tkey + " ID=" + id);
                rows.erase(rows.begin() + i);
                ctx_.saveLocked();
                ctx_.auditLocked(ses.user, "删除", tkey + " ID=" + id + " IP=" + req.clientIp);
                break;
            }
        }
        return makeRedirect("/list?t=" + tkey);
    }

    if (req.path == "/export") {
        const TableMeta* m = findMeta(qs["t"]);
        if (!m) return makeRedirect("/");
        RowFilter flt{qs["kw"], qs["cls"], qs["gender"], qs["min"], qs["max"]};
        int sortCol = qs["sort"].empty() ? -1 : std::atoi(qs["sort"].c_str());
        HttpResponse resp;
        resp.contentType = "text/csv; charset=utf-8";
        resp.extraHeaders.push_back("Content-Disposition: attachment; filename=\"" + m->key + ".csv\"");
        resp.body = renderCsvLocked(ctx_, *m, flt, sortCol, qs["dir"]);
        return resp;
    }

    return makeErrorPage(404, "页面不存在: " + req.path);
}
