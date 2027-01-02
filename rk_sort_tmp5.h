#pragma once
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
    int bands[5] = {0, 0, 0, 0, 0}; // >=90, 80-89, 70-79, 60-69, <60
    int unmatchedStudentCount = 0;
    std::map<std::string, GroupStat> byClass;
    std::map<std::string, GroupStat> byCourse;
};

ScoreSummary computeScoreSummaryLocked();

int countStudentsInClassLocked(const std::string& className);
std::vector<std::string> listStudentNamesInClassLocked(const std::string& className);
