#pragma once
#include "应用上下文容器.h"
#include "数据模型定义.h"
#include <string>
#include <vector>

std::string renderLoginPage(const std::string& err);
std::string renderDashboardLocked(const AppContext& ctx, const SessionInfo& ses);
std::string renderListLocked(const AppContext& ctx, const SessionInfo& ses, const TableMeta& m,
                             const RowFilter& filter, int page, int pageSize, int sortCol,
                             const std::string& sortDir, const std::string& notice);
std::string renderFormLocked(const AppContext& ctx, const SessionInfo& ses, const TableMeta& m,
                             const std::string& editId, const std::vector<std::string>& vals, const std::string& err);
std::string renderCsvLocked(const AppContext& ctx, const TableMeta& m, const RowFilter& filter,
                            int sortCol, const std::string& sortDir);
std::string renderProfilePage(const SessionInfo& ses, const std::string& msg, bool isErr);
std::string renderStatsLocked(const AppContext& ctx, const SessionInfo& ses);
std::string renderStudentDetailLocked(const AppContext& ctx, const SessionInfo& ses, const std::string& sid);
std::string renderLogsLocked(const AppContext& ctx, const SessionInfo& ses,
                             const std::string& fUser, const std::string& fAction, const std::string& fQuery);
std::string renderRankLocked(const AppContext& ctx, const SessionInfo& ses, const std::string& clsFilter);
std::string renderAlertsLocked(const AppContext& ctx, const SessionInfo& ses);
std::string renderGlobalSearchLocked(const AppContext& ctx, const SessionInfo& ses, const std::string& q);
std::string renderImportPage(const SessionInfo& ses, const std::string& report, bool isErr);
std::string renderSnapshotsLocked(const AppContext& ctx, const SessionInfo& ses, const std::string& msg);
std::string renderMonitorLocked(const AppContext& ctx, const SessionInfo& ses, size_t poolWorkers, size_t poolQueue);
std::string renderMaintenanceLocked(const AppContext& ctx, const SessionInfo& ses, const std::string& msg);
std::string renderApiDocsPage(const SessionInfo& ses);
