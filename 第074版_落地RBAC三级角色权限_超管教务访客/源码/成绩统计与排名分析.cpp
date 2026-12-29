#include "成绩统计与排名分析.h"
#include "通用工具函数.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>

double scoreToGpa(double score) {
    if (score >= 90.0) return 4.0;
    if (score >= 85.0) return 3.7;
    if (score >= 82.0) return 3.3;
    if (score >= 78.0) return 3.0;
    if (score >= 75.0) return 2.7;
    if (score >= 72.0) return 2.3;
    if (score >= 68.0) return 2.0;
    if (score >= 64.0) return 1.5;
    if (score >= 60.0) return 1.0;
    return 0.0;
}

ScoreSummary computeScoreSummaryLocked(const AppContext& ctx) {
    ScoreSummary out;
    std::map<std::string, std::string> stuClass;
    auto sit = ctx.tables.find("students");
    if (sit != ctx.tables.end()) {
        for (const auto& s : sit->second.rows) if (s.size() > 5) stuClass[s[1]] = s[5];
    }
    double sumAll = 0.0;
    int passAll = 0;
    auto scit = ctx.tables.find("scores");
    if (scit != ctx.tables.end()) {
        for (const auto& sc : scit->second.rows) {
            if (sc.size() <= 4) continue;
            double val = std::atof(sc[4].c_str());
            out.totalCount++;
            sumAll += val;
            if (val >= 60.0) passAll++;
            if (val >= 90.0) out.bands[0]++;
            else if (val >= 80.0) out.bands[1]++;
            else if (val >= 70.0) out.bands[2]++;
            else if (val >= 60.0) out.bands[3]++;
            else out.bands[4]++;

            auto f = stuClass.find(sc[1]);
            std::string clsName = (f == stuClass.end()) ? "未匹配学号" : f->second;
            if (f == stuClass.end()) out.unmatchedStudentCount++;
            GroupStat& gc = out.byClass[clsName];
            gc.count++; gc.sum += val; if (val >= 60.0) gc.passCount++;

            GroupStat& gk = out.byCourse[sc[3]];
            gk.count++; gk.sum += val; if (val >= 60.0) gk.passCount++;
        }
    }
    if (out.totalCount > 0) {
        out.avg = sumAll / out.totalCount;
        out.passRate = (passAll * 100.0) / out.totalCount;
    }
    return out;
}

int countStudentsInClassLocked(const AppContext& ctx, const std::string& className) {
    std::string target = normalizeClassKey(className);
    int cnt = 0;
    auto it = ctx.tables.find("students");
    if (it != ctx.tables.end()) {
        for (const auto& s : it->second.rows) {
            if (s.size() > 5 && normalizeClassKey(s[5]) == target) ++cnt;
        }
    }
    return cnt;
}

std::vector<std::string> listStudentNamesInClassLocked(const AppContext& ctx, const std::string& className) {
    std::string target = normalizeClassKey(className);
    std::vector<std::string> names;
    auto it = ctx.tables.find("students");
    if (it != ctx.tables.end()) {
        for (const auto& s : it->second.rows) {
            if (s.size() > 5 && normalizeClassKey(s[5]) == target) names.push_back(s[2] + "(" + s[1] + ")");
        }
    }
    return names;
}

std::vector<RankItem> computeRankLocked(const AppContext& ctx, const std::string& clsFilter) {
    std::map<std::string, double> courseCredit;
    auto cit = ctx.tables.find("courses");
    if (cit != ctx.tables.end()) {
        for (const auto& c : cit->second.rows) {
            if (c.size() > 4) {
                double cr = std::atof(c[4].c_str());
                courseCredit[c[1]] = cr > 0.0 ? cr : 1.0;
            }
        }
    }
    std::map<std::string, std::pair<std::string, std::string>> stuInfo;
    auto sit = ctx.tables.find("students");
    if (sit != ctx.tables.end()) {
        for (const auto& s : sit->second.rows) if (s.size() > 5) stuInfo[s[1]] = {s[2], s[5]};
    }
    struct Acc { RankItem item; double gpWeighted = 0.0; double credits = 0.0; };
    std::map<std::string, Acc> agg;
    auto scit = ctx.tables.find("scores");
    if (scit != ctx.tables.end()) {
        for (const auto& sc : scit->second.rows) {
            if (sc.size() <= 4) continue;
            std::string sid = sc[1];
            double val = std::atof(sc[4].c_str());
            double cr = courseCredit.count(sc[3]) ? courseCredit[sc[3]] : 1.0;
            Acc& acc = agg[sid];
            if (acc.item.stuId.empty()) {
                acc.item.stuId = sid;
                auto f = stuInfo.find(sid);
                if (f != stuInfo.end()) { acc.item.name = f->second.first; acc.item.cls = f->second.second; }
                else { acc.item.name = sc[2]; acc.item.cls = "未归属"; }
            }
            acc.item.courseCount++;
            acc.item.total += val;
            acc.gpWeighted += scoreToGpa(val) * cr;
            acc.credits += cr;
        }
    }
    std::vector<RankItem> res;
    std::string normFilter = clsFilter.empty() ? "" : normalizeClassKey(clsFilter);
    for (auto& kv : agg) {
        RankItem& it = kv.second.item;
        if (it.courseCount > 0) it.avg = it.total / it.courseCount;
        if (kv.second.credits > 0.0) it.gpa = kv.second.gpWeighted / kv.second.credits;
        if (!normFilter.empty() && normalizeClassKey(it.cls) != normFilter) continue;
        res.push_back(it);
    }
    std::sort(res.begin(), res.end(), [](const RankItem& a, const RankItem& b) {
        if (std::fabs(a.avg - b.avg) > 1e-6) return a.avg > b.avg;
        if (std::fabs(a.total - b.total) > 1e-6) return a.total > b.total;
        return a.stuId < b.stuId;
    });
    for (size_t i = 0; i < res.size(); ++i) {
        if (i > 0 && std::fabs(res[i].avg - res[i - 1].avg) < 1e-6) res[i].rank = res[i - 1].rank;
        else res[i].rank = static_cast<int>(i) + 1;
    }
    return res;
}

std::vector<SystemAlert> computeAlertsLocked(const AppContext& ctx) {
    std::vector<SystemAlert> out;
    auto scit = ctx.tables.find("scores");
    if (scit != ctx.tables.end()) {
        for (const auto& sc : scit->second.rows) {
            if (sc.size() > 4 && std::atof(sc[4].c_str()) < 60.0) {
                out.push_back({"high", "学业预警", sc[2] + "(" + sc[1] + ") 课程 " + sc[3] + " 不及格: " + sc[4],
                               "/stu_detail?sid=" + urlEncode(sc[1])});
            }
        }
    }
    auto dit = ctx.tables.find("dorms");
    if (dit != ctx.tables.end()) {
        for (const auto& d : dit->second.rows) {
            if (d.size() > 4) {
                int cap = std::atoi(d[3].c_str()), used = std::atoi(d[4].c_str());
                if (cap > 0 && used * 10 >= cap * 9) {
                    out.push_back({"medium", "宿舍容量", d[1] + " " + d[2] + " 入住率高 (" + d[4] + "/" + d[3] + ")",
                                   "/list?t=dorms"});
                }
            }
        }
    }
    auto tit = ctx.tables.find("tasks");
    if (tit != ctx.tables.end()) {
        for (const auto& t : tit->second.rows) {
            if (t.size() > 3 && t[3] != "已完成") {
                int days = 0;
                if (daysFromToday(t[2], days) && days < 0) {
                    out.push_back({"high", "任务逾期", "任务「" + t[1] + "」已逾期 " + std::to_string(-days) + " 天",
                                   "/list?t=tasks"});
                }
            }
        }
    }
    auto clit = ctx.tables.find("classes");
    if (clit != ctx.tables.end()) {
        for (const auto& c : clit->second.rows) {
            if (c.size() > 4) {
                int realCnt = countStudentsInClassLocked(ctx, c[2]);
                int declared = std::atoi(c[4].c_str());
                if (realCnt != declared) {
                    out.push_back({"medium", "人数偏差", c[2] + " 登记 " + c[4] + " 人，实际在读 " + std::to_string(realCnt) + " 人",
                                   "/list?t=classes"});
                }
            }
        }
    }
    return out;
}

HealthReport runHealthCheckLocked(const AppContext& ctx) {
    HealthReport r;
    r.hasBackupFile = ctx.storage->hasBackup();
    r.dbBytes = ctx.storage->databaseSizeBytes();
    std::set<std::string> sids;
    auto sit = ctx.tables.find("students");
    if (sit != ctx.tables.end()) {
        for (const auto& s : sit->second.rows) {
            if (s.size() > 1) {
                if (!sids.insert(s[1]).second) r.duplicateStudentIds++;
            }
        }
    }
    auto scit = ctx.tables.find("scores");
    if (scit != ctx.tables.end()) {
        for (const auto& sc : scit->second.rows) {
            if (sc.size() > 1 && !sids.count(sc[1])) r.orphanScores++;
        }
    }
    auto cit = ctx.tables.find("classes");
    if (cit != ctx.tables.end()) {
        for (const auto& c : cit->second.rows) {
            if (c.size() > 4 && countStudentsInClassLocked(ctx, c[2]) != std::atoi(c[4].c_str())) r.classDrifts++;
        }
    }
    return r;
}

int repairDatabaseLocked(AppContext& ctx) {
    int fixed = 0;
    std::set<std::string> sids;
    for (const auto& s : ctx.tables["students"].rows) if (s.size() > 1) sids.insert(s[1]);
    auto& srows = ctx.tables["scores"].rows;
    for (auto it = srows.begin(); it != srows.end(); ) {
        if (it->size() > 1 && !sids.count((*it)[1])) { it = srows.erase(it); fixed++; }
        else ++it;
    }
    for (auto& c : ctx.tables["classes"].rows) {
        if (c.size() > 4) {
            int realCnt = countStudentsInClassLocked(ctx, c[2]);
            std::string ns = std::to_string(realCnt);
            if (c[4] != ns) { c[4] = ns; fixed++; }
        }
    }
    if (fixed > 0) ctx.saveLocked();
    return fixed;
}
