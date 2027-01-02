#pragma once
#include "应用上下文容器.h"
#include <map>
#include <string>
#include <vector>

struct GroupStat {
    int count = 0;
    double sum = 0.0;
    int passCount = 0;
};

struct ScoreSummary {
    int totalCount = 0;
    double avg = 0.0;
    double passRate = 0.0;
    int bands[5] = {0, 0, 0, 0, 0};
    int unmatchedStudentCount = 0;
    std::map<std::string, GroupStat> byClass;
    std::map<std::string, GroupStat> byCourse;
};

struct RankItem {
    std::string stuId;
    std::string name;
    std::string cls;
    int courseCount = 0;
    double total = 0.0;
    double avg = 0.0;
    double gpa = 0.0;
    int rank = 1;
};

struct SystemAlert {
    std::string level;   // high / medium
    std::string category;
    std::string message;
    std::string link;
};

struct HealthReport {
    int orphanScores = 0;
    int classDrifts = 0;
    int duplicateStudentIds = 0;
    bool hasBackupFile = false;
    size_t dbBytes = 0;
};

double scoreToGpa(double score);
ScoreSummary computeScoreSummaryLocked(const AppContext& ctx);
int countStudentsInClassLocked(const AppContext& ctx, const std::string& className);
std::vector<std::string> listStudentNamesInClassLocked(const AppContext& ctx, const std::string& className);
std::vector<RankItem> computeRankLocked(const AppContext& ctx, const std::string& clsFilter);
std::vector<SystemAlert> computeAlertsLocked(const AppContext& ctx);
HealthReport runHealthCheckLocked(const AppContext& ctx);
int repairDatabaseLocked(AppContext& ctx);
