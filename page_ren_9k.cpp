#include "网页界面渲染.h"
#include "成绩统计与排名分析.h"
#include "SVG图表可视化.h"
#include "网页界面样式.h"
#include "通用工具函数.h"
#include "表单数据校验.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sstream>

static std::string renderShell(const std::string& active, const std::string& title,
                               const SessionInfo& ses, const std::string& body) {
    std::ostringstream h;
    h << "<!DOCTYPE html><html lang='zh-CN'><head><meta charset='utf-8'>"
      << "<meta name='viewport' content='width=device-width,initial-scale=1'>"
      << "<title>" << esc(title) << " - 学生信息管理系统</title><style>" << appStylesheet() << "</style></head><body>"
      << "<aside class='sidebar'><div class='brand'>学生信息管理系统</div><nav>"
      << "<a class='" << (active=="home"?"on":"") << "' href='/'>首页总览</a>"
      << "<a class='" << (active=="profile"?"on":"") << "' href='/profile'>个人中心</a>"
      << "<a class='" << (active=="stats"?"on":"") << "' href='/stats'>成绩统计</a>"
      << "<a class='" << (active=="rank"?"on":"") << "' href='/rank'>成绩排名</a>"
      << "<a class='" << (active=="logs"?"on":"") << "' href='/logs'>操作日志</a>";
    h << "<a class='" << (active=="alerts"?"on":"") << "' href='/alerts'>预警中心</a>";
    h << "<a class='" << (active=="import"?"on":"") << "' href='/import'>批量导入</a>";
    h << "<a class='" << (active=="snapshots"?"on":"") << "' href='/snapshots'>快照回滚</a>";
    h << "<a class='" << (active=="monitor"?"on":"") << "' href='/monitor'>系统监控</a>";
    h << "<a class='" << (active=="maintenance"?"on":"") << "' href='/maintenance'>数据体检</a>";
    h << "<a class='" << (active=="api-docs"?"on":"") << "' href='/api-docs'>API 文档</a>";
    for (const auto& m : getMetas()) {
        h << "<a class='" << (active==m.key?"on":"") << "' href='/list?t=" << m.key << "'>" << esc(m.title) << "</a>";
    }
    h << "</nav></aside><div class='main'><header class='topbar'><div><b>" << esc(title) << "</b></div>"
      << "<form class='no-print' method='get' action='/search' style='display:flex;gap:6px'><input name='q' placeholder='全局搜索 (/)' style='padding:5px 8px;border:1px solid #cbd5e1;border-radius:6px'><button class='btn sm'>搜全站</button></form>"
      << "<div><button class='btn gray sm no-print' type='button' onclick='toggleTheme()'>切换主题</button> <span>" << esc(ses.user) << " (" << esc(ses.role) << ")</span> "
      << "<a class='btn gray sm no-print' href='/logout'>退出</a></div></header>"
      << "<main class='content'>" << body << "</main>"
      << "<footer class='footer'>学生信息管理系统 " << APP_VERSION << " · C++14 Winsock2 零依赖工程版</footer></div>"
      << "<script>if(localStorage.getItem('sms_dark')==='1')document.body.classList.add('dark');function toggleTheme(){const d=document.body.classList.toggle('dark');localStorage.setItem('sms_dark',d?'1':'0');}</script><script>document.addEventListener('keydown',e=>{if(e.key==='/'&&document.activeElement.tagName!=='INPUT'){e.preventDefault();const el=document.querySelector('input[name=kw],input[name=q]');if(el)el.focus();}});</script></body></html>";
    return h.str();
}

std::string renderLoginPage(const std::string& err) {
    std::ostringstream h;
    h << "<!DOCTYPE html><html lang='zh-CN'><head><meta charset='utf-8'><title>登录 - 学生信息管理系统</title>"
      << "<style>" << appStylesheet() << "</style></head>"
      << "<body style='display:flex;align-items:center;justify-content:center;min-height:100vh;background:linear-gradient(135deg,#26374a,#12807a)'>"
      << "<form method='post' action='/login' class='card' style='width:360px'>"
      << "<h2 style='text-align:center;margin-bottom:14px'>学生信息管理系统 " << APP_VERSION << "</h2>";
    if (!err.empty()) h << "<div class='err'>" << esc(err) << "</div>";
    h << "<p style='margin-bottom:12px'>用户名<br><input name='username' value='admin' style='width:100%;padding:8px'></p>"
      << "<p style='margin-bottom:16px'>密码<br><input name='password' type='password' style='width:100%;padding:8px'></p>"
      << "<button class='btn' style='width:100%' type='submit'>登 录</button>"
      << "<p style='text-align:center;color:#94a3b8;font-size:12px;margin-top:12px'>默认账号 admin / 123</p></form></body></html>";
    return h.str();
}

std::string renderDashboardLocked(const AppContext& ctx, const SessionInfo& ses) {
    std::ostringstream h;
    h << "<div class='card'><h2>欢迎使用学生信息管理系统 (" << APP_VERSION << ")</h2><div class='cards'>";
    for (const auto& m : getMetas()) {
        if (m.key == "admins") continue;
        auto it = ctx.tables.find(m.key);
        size_t cnt = (it == ctx.tables.end()) ? 0 : it->second.rows.size();
        h << "<a class='stat' href='/list?t=" << m.key << "'><div class='n'>" << cnt
          << "</div><div class='t'>" << esc(m.title) << "</div></a>";
    }
    h << "</div></div><div class='card'><h3>待办到期提醒（逾期 / 7天内）</h3><ul>";
    int todoCnt = 0;
    auto tit = ctx.tables.find("tasks");
    if (tit != ctx.tables.end()) {
        for (const auto& t : tit->second.rows) {
            if (t.size() <= 3 || t[3] == "已完成") continue;
            int d = 0;
            if (daysFromToday(t[2], d) && d <= 7) {
                todoCnt++;
                const char* cls = d < 0 ? "due-over" : (d == 0 ? "due-today" : "due-soon");
                std::string tag = d < 0 ? ("逾期" + std::to_string(-d) + "天") : (d == 0 ? "今日截止" : (std::to_string(d) + "天后"));
                h << "<li style='margin:6px 0'>" << esc(t[1]) << " (" << esc(t[2]) << ")"
                  << "<span class='badge-due " << cls << "'>" << tag << "</span></li>";
            }
        }
    }
    if (todoCnt == 0) h << "<li style='color:#7a8b9a'>暂无紧急待办任务</li>";
    h << "</ul></div>";
    return renderShell("home", "首页总览", ses, h.str());
}

static void sortRows(std::vector<std::vector<std::string>>& rows, int sortCol, const std::string& sortDir) {
    if (sortDir != "asc" && sortDir != "desc") return;
    bool desc = (sortDir == "desc");
    size_t colIdx = (sortCol < 0) ? 0 : static_cast<size_t>(sortCol + 1);
    auto isNum = [](const std::string& s, double& out) -> bool {
        if (s.empty()) return false;
        char* end = nullptr;
        out = std::strtod(s.c_str(), &end);
        return end && *end == '\0';
    };
    std::stable_sort(rows.begin(), rows.end(), [&](const std::vector<std::string>& a, const std::vector<std::string>& b) {
        std::string sa = colIdx < a.size() ? a[colIdx] : "";
        std::string sb = colIdx < b.size() ? b[colIdx] : "";
        if (sa.empty() != sb.empty()) return !sa.empty();
        double da = 0, db = 0;
        if (isNum(sa, da) && isNum(sb, db)) {
            if (da != db) return desc ? (da > db) : (da < db);
        } else if (sa != sb) {
            return desc ? (sa > sb) : (sa < sb);
        }
        return std::atoi(a[0].c_str()) < std::atoi(b[0].c_str());
    });
}

static std::vector<std::vector<std::string>> filterTableLocked(const AppContext& ctx, const TableMeta& m, const RowFilter& filter) {
    std::vector<std::vector<std::string>> hits;
    auto it = ctx.tables.find(m.key);
    if (it == ctx.tables.end()) return hits;
    std::string lkw = toLower(trim(filter.kw));
    for (const auto& r : it->second.rows) {
        if (!lkw.empty()) {
            bool ok = false;
            for (size_t i = 1; i < r.size(); ++i) if (toLower(r[i]).find(lkw) != std::string::npos) { ok = true; break; }
            if (!ok) continue;
        }
        if (m.key == "students") {
            if (!filter.cls.empty() && r.size() > 5 && r[5] != filter.cls) continue;
            if (!filter.gender.empty() && r.size() > 3 && r[3] != filter.gender) continue;
        }
        if (m.key == "scores" && r.size() > 4) {
            double sv = std::atof(r[4].c_str());
            if (!filter.minScore.empty() && sv < std::atof(filter.minScore.c_str())) continue;
            if (!filter.maxScore.empty() && sv > std::atof(filter.maxScore.c_str())) continue;
        }
        hits.push_back(r);
    }
    return hits;
}

std::string renderListLocked(const AppContext& ctx, const SessionInfo& ses, const TableMeta& m,
                             const RowFilter& filter, int page, int pageSize, int sortCol,
                             const std::string& sortDir, const std::string& notice) {
    auto hits = filterTableLocked(ctx, m, filter);
    sortRows(hits, sortCol, sortDir);
    int ps = (pageSize == 20 || pageSize == 50) ? pageSize : 10;
    int total = static_cast<int>(hits.size());
    int totalPages = (total + ps - 1) / ps;
    if (totalPages < 1) totalPages = 1;
    if (page < 1) page = 1;
    if (page > totalPages) page = totalPages;
    int startIdx = (page - 1) * ps;
    int endIdx = std::min(total, startIdx + ps);
    bool canEdit = roleCanWrite(ses.role) && (m.key != "admins" || roleCanManageAdmins(ses.role));

    std::ostringstream h;
    h << "<div class='card'><h3>" << esc(m.title) << " (共 " << total << " 条)</h3>";
    if (!notice.empty()) h << "<div class='err'>" << esc(notice) << "</div>";
    h << "<div class='no-print' style='margin:12px 0;display:flex;justify-content:space-between;flex-wrap:wrap;gap:8px'>"
      << "<form method='get' action='/list'><input type='hidden' name='t' value='" << m.key << "'>"
      << "<input name='kw' placeholder='模糊搜索...' value='" << esc(filter.kw) << "'>";
    if (m.key == "students") {
        h << " <select name='gender'><option value=''>全部性别</option>"
          << "<option value='男'" << (filter.gender=="男"?" selected":"") << ">男</option>"
          << "<option value='女'" << (filter.gender=="女"?" selected":"") << ">女</option></select>"
          << " <input name='cls' placeholder='班级' value='" << esc(filter.cls) << "'>";
    }
    if (m.key == "scores") {
        h << " <input name='min' placeholder='最低分' value='" << esc(filter.minScore) << "' style='width:72px'>"
          << " <input name='max' placeholder='最高分' value='" << esc(filter.maxScore) << "' style='width:72px'>";
    }
    h << " <button class='btn sm'>搜索</button> <a class='btn gray sm' href='/list?t=" << m.key << "'>重置</a></form><div>";
    if (canEdit) h << "<a class='btn sm' href='/add?t=" << m.key << "'>" << esc(m.addLabel) << "</a> ";
    h << "<a class='btn gray sm' href='/export?t=" << m.key << "&kw=" << urlEncode(filter.kw)
      << "&sort=" << sortCol << "&dir=" << sortDir << "'>导出 CSV</a></div></div>";

    auto nextDir = [&](int col) -> std::string {
        return (sortCol == col && sortDir == "asc") ? "desc" : "asc";
    };
    h << "<div class='tbl-wrap'>";
    if (canEdit && m.key != "classes") {
        h << "<form method='post' action='/batch_del'><input type='hidden' name='t' value='" << m.key << "'>";
        h << "<input type='hidden' name='_csrf' value='" << esc(ses.csrfToken) << "'>";
    }
    h << "<table><tr>";
    if (canEdit && m.key != "classes") h << "<th class='no-print'>选</th>";
    h << "<th><a href='/list?t=" << m.key << "&kw=" << urlEncode(filter.kw) << "&sort=-1&dir=" << nextDir(-1) << "'>ID</a></th>";
    for (size_t i = 0; i < m.fields.size(); ++i) {
        h << "<th><a href='/list?t=" << m.key << "&kw=" << urlEncode(filter.kw)
          << "&sort=" << i << "&dir=" << nextDir(static_cast<int>(i)) << "'>" << esc(m.fields[i]) << "</a></th>";
    }
    if (m.key == "classes") h << "<th>实际在读人数</th>";
    h << "<th class='no-print'>操作</th></tr>";
    for (int idx = startIdx; idx < endIdx; ++idx) {
        const auto& r = hits[idx];
        h << "<tr>";
        if (canEdit && m.key != "classes") h << "<td class='no-print'><input type='checkbox' name='ids' value='" << esc(r[0]) << "'></td>";
        for (size_t i = 0; i < r.size(); ++i) {
            std::string val = (m.key == "admins" && i == 2) ? "******" : r[i];
            if (m.key == "students" && i == 2 && r.size() > 1) {
                h << "<td><a href='/stu_detail?sid=" << urlEncode(r[1]) << "'>" << esc(val) << "</a></td>";
            } else {
                h << "<td>" << esc(val) << "</td>";
            }
        }
        if (m.key == "classes") {
            int realCnt = r.size() > 2 ? countStudentsInClassLocked(ctx, r[2]) : 0;
            int declCnt = r.size() > 4 ? std::atoi(r[4].c_str()) : 0;
            h << "<td style='color:" << (realCnt != declCnt ? "#c9302c;font-weight:700" : "#12807a") << "'>" << realCnt << "</td>";
        }
        h << "<td class='no-print'>";
        if (canEdit) {
            h << "<a class='btn sm' href='/add?t=" << m.key << "&id=" << esc(r[0]) << "'>编辑</a> "
              << "<a class='btn red sm' href='/del?t=" << m.key << "&id=" << esc(r[0]) << "'>删除</a>";
        } else {
            h << "<span style='color:#94a3b8'>只读</span>";
        }
        h << "</td></tr>";
    }
    h << "</table>";
    if (canEdit && m.key != "classes") {
        h << "<div class='no-print' style='margin-top:8px'><button class='btn red sm' type='submit'>批量删除选中</button></div></form>";
    }
    h << "</div>";
    if (totalPages > 1) {
        h << "<div class='pager no-print'><span>第 " << page << " / " << totalPages << " 页</span>";
        if (page > 1) h << "<a class='btn gray sm' href='/list?t=" << m.key << "&kw=" << urlEncode(filter.kw)
                        << "&page=" << (page - 1) << "&ps=" << ps << "&sort=" << sortCol << "&dir=" << sortDir << "'>上一页</a>";
        if (page < totalPages) h << "<a class='btn gray sm' href='/list?t=" << m.key << "&kw=" << urlEncode(filter.kw)
                                 << "&page=" << (page + 1) << "&ps=" << ps << "&sort=" << sortCol << "&dir=" << sortDir << "'>下一页</a>";
        h << "</div>";
    }
    h << "</div>";
    return renderShell(m.key, m.title, ses, h.str());
}

std::string renderFormLocked(const AppContext& ctx, const SessionInfo& ses, const TableMeta& m,
                             const std::string& editId, const std::vector<std::string>& vals, const std::string& err) {
    std::ostringstream h;
    h << "<div class='card'><h3>" << (editId.empty() ? esc(m.addLabel) : ("编辑" + esc(m.title))) << "</h3>";
    if (!err.empty()) h << "<div class='err'>" << esc(err) << "</div>";
    h << "<form method='post' action='/save'><input type='hidden' name='t' value='" << m.key
      << "'><input type='hidden' name='id' value='" << esc(editId) << "'>";
    h << "<input type='hidden' name='_csrf' value='" << esc(ses.csrfToken) << "'>";
    for (size_t i = 0; i < m.fields.size(); ++i) {
        std::string cur = i < vals.size() ? vals[i] : "";
        if (m.key == "admins" && i == 1 && !editId.empty()) cur = "";
        std::string hint = fieldHint(m.key, i);
        auto opts = fieldOptionsLocked(ctx, m.key, i, cur);
        h << "<p style='margin:10px 0'><label>" << esc(m.fields[i]);
        if (!hint.empty()) h << " <small style='color:#7a8b9a'>(" << esc(hint) << ")</small>";
        h << "</label><br>";
        if (!opts.empty()) {
            h << "<select name='f" << i << "' style='width:100%;max-width:420px;padding:8px'>";
            for (const auto& o : opts) {
                h << "<option value='" << esc(o) << "'" << (o == cur ? " selected" : "") << ">" << esc(o) << "</option>";
            }
            h << "</select>";
        } else {
            std::string typeAttr = (m.key == "admins" && i == 1) ? "password" : "text";
            h << "<input type='" << typeAttr << "' name='f" << i << "' value='" << esc(cur)
              << "' style='width:100%;max-width:420px;padding:8px'>";
        }
        h << "</p>";
    }
    h << "<button class='btn' type='submit'>保 存</button> <a class='btn gray' href='/list?t=" << m.key << "'>返 回</a></form></div>";
    return renderShell(m.key, m.title, ses, h.str());
}

std::string renderCsvLocked(const AppContext& ctx, const TableMeta& m, const RowFilter& filter,
                            int sortCol, const std::string& sortDir) {
    auto hits = filterTableLocked(ctx, m, filter);
    sortRows(hits, sortCol, sortDir);
    std::ostringstream csv;
    csv << "\xEF\xBB\xBFID";
    for (const auto& f : m.fields) csv << "," << csvEscape(f);
    csv << "\r\n";
    for (const auto& r : hits) {
        for (size_t i = 0; i < r.size(); ++i) {
            if (i) csv << ",";
            std::string val = (m.key == "admins" && i == 2) ? "******" : r[i];
            csv << csvEscape(val);
        }
        csv << "\r\n";
    }
    return csv.str();
}

std::string renderProfilePage(const SessionInfo& ses, const std::string& msg, bool isErr) {
    std::ostringstream h;
    h << "<div class='card'><h3>修改密码</h3>";
    if (!msg.empty()) h << "<div class='" << (isErr ? "err" : "tip") << "'>" << esc(msg) << "</div>";
    h << "<form method='post' action='/profile'>";
    h << "<input type='hidden' name='_csrf' value='" << esc(ses.csrfToken) << "'>";
    h << "<p style='margin:8px 0'>原密码: <input type='password' name='old_pwd'></p>"
      << "<p style='margin:8px 0'>新密码: <input type='password' name='new_pwd'></p>"
      << "<p style='margin:8px 0'>确认新密码: <input type='password' name='new_pwd2'></p>"
      << "<button class='btn' type='submit'>保存新密码</button></form></div>"
      << "<div class='card'><h3>数据备份</h3><a class='btn' href='/backup'>下载数据库备份 (.db)</a></div>";
    return renderShell("profile", "个人中心", ses, h.str());
}

std::string renderStatsLocked(const AppContext& ctx, const SessionInfo& ses) {
    ScoreSummary st = computeScoreSummaryLocked(ctx);
    char buf[64];
    std::ostringstream h;
    h << "<div class='card'><h3>成绩统计分析</h3>";
    if (st.totalCount == 0) {
        h << "<p class='tip'>暂无成绩数据</p>";
    } else {
        std::snprintf(buf, sizeof(buf), "%.2f", st.avg); std::string avgStr = buf;
        std::snprintf(buf, sizeof(buf), "%.1f%%", st.passRate); std::string passStr = buf;
        h << "<div class='cards'>"
          << "<div class='stat'><div class='n'>" << st.totalCount << "</div><div class='t'>成绩条数</div></div>"
          << "<div class='stat'><div class='n'>" << avgStr << "</div><div class='t'>总平均分</div></div>"
          << "<div class='stat'><div class='n'>" << passStr << "</div><div class='t'>及格率</div></div>"
          << "<div class='stat'><div class='n'>" << st.unmatchedStudentCount << "</div><div class='t'>未匹配学号</div></div>"
          << "</div>";
        std::vector<std::pair<std::string, double>> bandBars = {
            {"优秀(90-100)", static_cast<double>(st.bands[0])},
            {"良好(80-89)",  static_cast<double>(st.bands[1])},
            {"中等(70-79)",  static_cast<double>(st.bands[2])},
            {"及格(60-69)",  static_cast<double>(st.bands[3])},
            {"不及格(<60)",  static_cast<double>(st.bands[4])}
        };
        h << renderSvgBarChart("五档分数段人数分布", bandBars, 0.0, "#12807a");
        std::vector<std::pair<std::string, double>> courseBars;
        for (const auto& kv : st.byCourse) {
            courseBars.push_back({kv.first, kv.second.count ? kv.second.sum / kv.second.count : 0.0});
        }
        h << renderSvgBarChart("各课程平均分对比", courseBars, 100.0, "#2563eb");
        h << "<h4 style='margin-top:14px'>课程明细</h4><table><tr><th>课程</th><th>人数</th><th>均分</th></tr>";
        for (const auto& kv : st.byCourse) {
            std::snprintf(buf, sizeof(buf), "%.2f", kv.second.count ? kv.second.sum / kv.second.count : 0.0);
            h << "<tr><td>" << esc(kv.first) << "</td><td>" << kv.second.count << "</td><td>" << buf << "</td></tr>";
        }
        h << "</table>";
    }
    h << "</div>";
    return renderShell("stats", "成绩统计", ses, h.str());
}

std::string renderStudentDetailLocked(const AppContext& ctx, const SessionInfo& ses, const std::string& sid) {
    std::ostringstream h;
    h << "<div class='card'><div style='display:flex;justify-content:space-between;align-items:center'><h3>学生成绩档案</h3><button class='btn gray sm no-print' type='button' onclick='window.print()'>打印 / 导出 PDF</button></div>";
    const std::vector<std::string>* stu = nullptr;
    auto sit = ctx.tables.find("students");
    if (sit != ctx.tables.end()) {
        for (const auto& r : sit->second.rows) if (r.size() > 1 && r[1] == sid) { stu = &r; break; }
    }
    if (!stu) {
        h << "<div class='err'>未找到学号为 " << esc(sid) << " 的学生记录</div></div>";
        return renderShell("students", "学生档案", ses, h.str());
    }
    h << "<p style='margin:10px 0'><b>学号:</b> " << esc((*stu)[1]) << " &nbsp; <b>姓名:</b> " << esc((*stu)[2])
      << " &nbsp; <b>性别:</b> " << esc((*stu)[3]) << " &nbsp; <b>班级:</b> " << esc((*stu)[5]) << "</p>";
    double sum = 0, gpSum = 0, hi = -1; int cnt = 0, fail = 0;
    h << "<table><tr><th>课程</th><th>成绩</th><th>绩点(4.0)</th></tr>";
    auto scit = ctx.tables.find("scores");
    if (scit != ctx.tables.end()) {
        for (const auto& sc : scit->second.rows) {
            if (sc.size() > 4 && sc[1] == sid) {
                double val = std::atof(sc[4].c_str());
                double gp = scoreToGpa(val);
                sum += val; gpSum += gp; cnt++; if (val > hi) hi = val; if (val < 60.0) fail++;
                char gb[16]; std::snprintf(gb, sizeof(gb), "%.1f", gp);
                h << "<tr><td>" << esc(sc[3]) << "</td><td>" << esc(sc[4]) << "</td><td>" << gb << "</td></tr>";
            }
        }
    }
    h << "</table>";
    if (cnt > 0) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "平均分 %.2f / 平均GPA %.2f / 最高分 %.1f / 不及格 %d 门", sum / cnt, gpSum / cnt, hi, fail);
        h << "<p class='tip' style='margin-top:12px'>" << buf << "</p>";
    }
    h << "<a class='btn gray no-print' href='/list?t=students'>返回学生列表</a></div>";
    return renderShell("students", "学生成绩档案", ses, h.str());
}

std::string renderLogsLocked(const AppContext& ctx, const SessionInfo& ses,
                             const std::string& fUser, const std::string& fAction, const std::string& fQuery) {
    auto logs = ctx.readAuditLogsLocked(fUser, fAction, fQuery, 300);
    std::ostringstream h;
    h << "<div class='card'><h3>操作审计日志 (命中 " << logs.size() << " 条)</h3>"
      << "<form class='no-print' method='get' action='/logs' style='margin:10px 0'>"
      << "用户:<input name='u' value='" << esc(fUser) << "'> "
      << "类型:<input name='action' value='" << esc(fAction) << "'> "
      << "关键字:<input name='q' value='" << esc(fQuery) << "'> "
      << "<button class='btn sm'>筛选</button> <a class='btn gray sm' href='/logs'>清空</a> "
      << "<a class='btn gray sm' href='/logs/export'>导出日志 CSV</a></form>"
      << "<table><tr><th>时间</th><th>用户</th><th>操作</th><th>详情</th></tr>";
    for (const auto& e : logs) {
        h << "<tr><td>" << esc(e.time) << "</td><td>" << esc(e.user) << "</td><td>"
          << esc(e.action) << "</td><td>" << esc(e.detail) << "</td></tr>";
    }
    if (logs.empty()) h << "<tr><td colspan='4'>暂无匹配审计记录</td></tr>";
    h << "</table></div>";
    return renderShell("logs", "操作日志", ses, h.str());
}

std::string renderRankLocked(const AppContext& ctx, const SessionInfo& ses, const std::string& clsFilter) {
    auto list = computeRankLocked(ctx, clsFilter);
    std::ostringstream h;
    h << "<div class='card'><div style='display:flex;justify-content:space-between;align-items:center'><h3>学生成绩排名榜</h3><button class='btn gray sm no-print' type='button' onclick='window.print()'>打印 / 导出 PDF</button></div>"
      << "<form class='no-print' method='get' action='/rank' style='margin:10px 0'>"
      << "班级:<input name='cls' value='" << esc(clsFilter) << "'> <button class='btn sm'>筛选</button> "
      << "<a class='btn gray sm' href='/rank'>全部</a></form>"
      << "<table><tr><th>排名</th><th>学号</th><th>姓名</th><th>班级</th><th>课程数</th><th>总分</th><th>平均分</th><th>GPA (4.0)</th></tr>";
    for (const auto& r : list) {
        char ab[32], tb[32];
        std::snprintf(ab, sizeof(ab), "%.2f", r.avg);
        std::snprintf(tb, sizeof(tb), "%.1f", r.total);
        h << "<tr><td>" << r.rank << "</td><td>" << esc(r.stuId)
          << "</td><td><a href='/stu_detail?sid=" << urlEncode(r.stuId) << "'>" << esc(r.name) << "</a></td>"
          << "<td>" << esc(r.cls) << "</td><td>" << r.courseCount << "</td><td>" << tb << "</td><td><b>" << ab << "</b></td>";
            char gpaBuf[16];
            std::snprintf(gpaBuf, sizeof(gpaBuf), "%.2f", r.gpa);
            h << "<td>" << gpaBuf << "</td>";
        h << "</tr>";
    }
    if (list.empty()) h << "<tr><td colspan='8'>暂无数据</td></tr>";
    h << "</table></div>";
    return renderShell("rank", "成绩排名榜", ses, h.str());
}

std::string renderAlertsLocked(const AppContext& ctx, const SessionInfo& ses) {
    auto alerts = computeAlertsLocked(ctx);
    std::ostringstream h;
    h << "<div class='card'><h3>学业与运维预警中心 (共 " << alerts.size() << " 条)</h3><table><tr><th>级别</th><th>分类</th><th>说明</th><th>操作</th></tr>";
    for (const auto& a : alerts) {
        h << "<tr><td><span class='badge-due " << (a.level == "high" ? "due-over" : "due-today") << "'>"
          << esc(a.level) << "</span></td><td>" << esc(a.category) << "</td><td>" << esc(a.message)
          << "</td><td><a class='btn sm' href='" << esc(a.link) << "'>查看</a></td></tr>";
    }
    if (alerts.empty()) h << "<tr><td colspan='4'>一切正常，暂无预警项</td></tr>";
    h << "</table></div>";
    return renderShell("alerts", "预警中心", ses, h.str());
}

std::string renderGlobalSearchLocked(const AppContext& ctx, const SessionInfo& ses, const std::string& q) {
    std::string lq = toLower(trim(q));
    std::ostringstream h;
    h << "<div class='card'><h3>全站跨表搜索: " << esc(q) << "</h3>";
    if (lq.empty()) {
        h << "<p class='tip'>请输入关键词进行全站检索</p>";
    } else {
        int totalHits = 0;
        for (const auto& m : getMetas()) {
            if (m.key == "admins") continue;
            auto it = ctx.tables.find(m.key);
            if (it == ctx.tables.end()) continue;
            int cnt = 0;
            for (const auto& r : it->second.rows) {
                for (size_t i = 1; i < r.size(); ++i) {
                    if (toLower(r[i]).find(lq) != std::string::npos) { cnt++; break; }
                }
            }
            if (cnt > 0) {
                totalHits += cnt;
                h << "<p style='margin:8px 0'><b>" << esc(m.title) << "</b> 命中 " << cnt
                  << " 条 — <a class='btn sm' href='/list?t=" << m.key << "&kw=" << urlEncode(q) << "'>前往查看</a></p>";
            }
        }
        if (totalHits == 0) h << "<p class='tip'>9 张业务表中均未找到匹配结果</p>";
    }
    h << "</div>";
    return renderShell("home", "全局搜索", ses, h.str());
}

std::string renderImportPage(const SessionInfo& ses, const std::string& report, bool isErr) {
    std::ostringstream h;
    h << "<div class='card'><h3>CSV 批量导入（学生 / 成绩）</h3>";
    if (!report.empty()) h << "<div class='" << (isErr ? "err" : "tip") << "'>" << esc(report) << "</div>";
    h << "<p class='tip'>学生格式每行：学号,姓名,性别,年龄,班级,联系电话；成绩格式每行：学号,姓名,课程,成绩</p>"
      << "<form method='post' action='/import'>";
    h << "<input type='hidden' name='_csrf' value='" << esc(ses.csrfToken) << "'>";
    h << "<p style='margin:8px 0'>目标表: <select name='t'><option value='students'>学生信息</option><option value='scores'>成绩信息</option></select></p>"
      << "<p style='margin:8px 0'><textarea name='csv_text' rows='8' style='width:100%;padding:8px' placeholder='2026090,林冲,男,20,计科2601,13800000090'></textarea></p>"
      << "<button class='btn' type='submit'>开始校验并导入</button></form></div>";
    return renderShell("import", "批量导入", ses, h.str());
}

std::string renderSnapshotsLocked(const AppContext& ctx, const SessionInfo& ses, const std::string& msg) {
    std::ostringstream h;
    h << "<div class='card'><h3>数据快照与一键回滚</h3>";
    if (!msg.empty()) h << "<div class='tip'>" << esc(msg) << "</div>";
    const auto& items = ctx.snapshots.list();
    if (items.empty()) {
        h << "<p class='tip'>暂无历史快照（执行增删改操作后会自动留存最近 10 次快照）</p>";
    } else {
        h << "<table><tr><th>快照ID</th><th>时间</th><th>变更原因</th><th>操作</th></tr>";
        for (const auto& s : items) {
            h << "<tr><td>#" << s.id << "</td><td>" << esc(s.timestamp) << "</td><td>" << esc(s.reason)
              << "</td><td><form method='post' action='/snapshots' style='display:inline'>"
              << "<input type='hidden' name='_csrf' value='" << esc(ses.csrfToken) << "'>"
              << "<input type='hidden' name='snap_id' value='" << s.id << "'>"
              << "<button class='btn sm'>恢复此快照</button></form></td></tr>";
        }
        h << "</table>";
    }
    h << "</div>";
    return renderShell("snapshots", "快照回滚", ses, h.str());
}

std::string renderMonitorLocked(const AppContext& ctx, const SessionInfo& ses, size_t poolWorkers, size_t poolQueue) {
    long long up = static_cast<long long>(std::time(nullptr) - ctx.startTime);
    uint64_t reqs = ctx.totalRequests.load();
    double avgMs = reqs > 0 ? (static_cast<double>(ctx.totalLatencyUs.load()) / 1000.0 / static_cast<double>(reqs)) : 0.0;
    char lbuf[32]; std::snprintf(lbuf, sizeof(lbuf), "%.2f ms", avgMs);
    std::ostringstream h;
    h << "<div class='card'><h3>系统运行监控仪表盘</h3><div class='cards'>"
      << "<div class='stat'><div class='n'>" << up << "s</div><div class='t'>运行时长</div></div>"
      << "<div class='stat'><div class='n'>" << reqs << "</div><div class='t'>累计请求</div></div>"
      << "<div class='stat'><div class='n'>" << lbuf << "</div><div class='t'>平均耗时</div></div>"
      << "<div class='stat'><div class='n'>" << ctx.sessions.size() << "</div><div class='t'>活跃会话</div></div>"
      << "<div class='stat'><div class='n'>" << poolWorkers << "</div><div class='t'>工作线程数</div></div>"
      << "<div class='stat'><div class='n'>" << poolQueue << "</div><div class='t'>待处理队列</div></div>"
      << "<div class='stat'><div class='n'>" << ctx.storage->databaseSizeBytes() << " B</div><div class='t'>数据库体积</div></div>"
      << "<div class='stat'><div class='n'>" << (ctx.storage->hasBackup() ? "正常" : "无") << "</div><div class='t'>备份文件状态</div></div>"
      << "</div></div>";
    return renderShell("monitor", "系统监控", ses, h.str());
}

std::string renderMaintenanceLocked(const AppContext& ctx, const SessionInfo& ses, const std::string& msg) {
    HealthReport r = runHealthCheckLocked(ctx);
    std::ostringstream h;
    h << "<div class='card'><h3>数据库完整性体检与维护</h3>";
    if (!msg.empty()) h << "<div class='tip'>" << esc(msg) << "</div>";
    h << "<table><tr><th>检查项</th><th>结果</th></tr>"
      << "<tr><td>孤儿成绩记录（学号不存在）</td><td>" << r.orphanScores << "</td></tr>"
      << "<tr><td>班级人数登记偏差</td><td>" << r.classDrifts << "</td></tr>"
      << "<tr><td>重复学号检测</td><td>" << r.duplicateStudentIds << "</td></tr>"
      << "<tr><td>备份文件 (.bak)</td><td>" << (r.hasBackupFile ? "存在" : "缺失") << "</td></tr></table>"
      << "<form method='post' action='/maintenance' style='margin-top:14px'>";
    h << "<input type='hidden' name='_csrf' value='" << esc(ses.csrfToken) << "'>";
    h << "<button class='btn' type='submit'>一键自动修复偏差与孤儿记录</button></form></div>";
    return renderShell("maintenance", "数据体检", ses, h.str());
}

std::string renderApiDocsPage(const SessionInfo& ses) {
    std::ostringstream h;
    h << "<div class='card'><h3>RESTful JSON API v1 交互文档</h3>"
      << "<table><tr><th>端点</th><th>说明</th><th>在线试调</th></tr>"
      << "<tr><td><code>GET /api/v1/health</code></td><td>健康检查与运行指标</td><td><button class='btn sm' onclick=\"tryApi('/api/v1/health')\">测试</button></td></tr>"
      << "<tr><td><code>GET /api/v1/stats</code></td><td>全库统计与分数段分布</td><td><button class='btn sm' onclick=\"tryApi('/api/v1/stats')\">测试</button></td></tr>"
      << "<tr><td><code>GET /api/v1/students</code></td><td>学生列表 JSON</td><td><button class='btn sm' onclick=\"tryApi('/api/v1/students')\">测试</button></td></tr>"
      << "<tr><td><code>GET /api/v1/scores</code></td><td>成绩列表 JSON</td><td><button class='btn sm' onclick=\"tryApi('/api/v1/scores')\">测试</button></td></tr>"
      << "<tr><td><code>GET /api/v1/rank</code></td><td>含 GPA 排名榜 JSON</td><td><button class='btn sm' onclick=\"tryApi('/api/v1/rank')\">测试</button></td></tr>"
      << "</table><pre id='api-out' style='margin-top:14px;background:#0f172a;color:#38bdf8;padding:14px;border-radius:8px;overflow:auto'>点击上方测试按钮查看实时 JSON 返回...</pre>"
      << "<script>async function tryApi(u){const r=await fetch(u);document.getElementById('api-out').textContent=await r.text();}</script></div>";
    return renderShell("api-docs", "API 文档", ses, h.str());
}
