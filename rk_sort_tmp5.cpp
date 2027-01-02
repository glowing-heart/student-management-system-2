#include "成绩统计与排名分析.h"
#include "数据模型定义.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

ScoreSummary computeScoreSummaryLocked() {
    ScoreSummary out;
    std::map<std::string, std::string> stuClass;
    for (const auto& s : g_tables["students"].rows) {
        if (s.size() > 5) stuClass[s[1]] = s[5];
    }
    double sumAll = 0.0;
    int passAll = 0;
    for (const auto& sc : g_tables["scores"].rows) {
        if (sc.size() <= 4) continue;
        double v = std::atof(sc[4].c_str());
        out.totalCount++;
        sumAll += v;
        if (v >= 60.0) passAll++;
        if (v >= 90.0) out.bands[0]++;
        else if (v >= 80.0) out.bands[1]++;
        else if (v >= 70.0) out.bands[2]++;
        else if (v >= 60.0) out.bands[3]++;
        else out.bands[4]++;

        auto it = stuClass.find(sc[1]);
        std::string clsName = (it == stuClass.end()) ? "未匹配学号" : it->second;
        if (it == stuClass.end()) out.unmatchedStudentCount++;
        GroupStat& gc = out.byClass[clsName];
        gc.count++; gc.sum += v; if (v >= 60.0) gc.passCount++;

        GroupStat& gk = out.byCourse[sc[3]];
        gk.count++; gk.sum += v; if (v >= 60.0) gk.passCount++;
    }
    if (out.totalCount > 0) {
        out.avg = sumAll / out.totalCount;
        out.passRate = (passAll * 100.0) / out.totalCount;
    }
    return out;
}

int countStudentsInClassLocked(const std::string& className) {
    std::string target = normalizeClassKey(className);
    int cnt = 0;
    for (const auto& s : g_tables["students"].rows) {
        if (s.size() > 5 && normalizeClassKey(s[5]) == target) ++cnt;
    }
    return cnt;
}

std::vector<std::string> listStudentNamesInClassLocked(const std::string& className) {
    std::string target = normalizeClassKey(className);
    std::vector<std::string> names;
    for (const auto& s : g_tables["students"].rows) {
        if (s.size() > 5 && normalizeClassKey(s[5]) == target) names.push_back(s[2] + "(" + s[1] + ")");
    }
    return names;
}
