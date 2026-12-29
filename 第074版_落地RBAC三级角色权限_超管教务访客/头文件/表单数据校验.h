#pragma once
#include "应用上下文容器.h"
#include "数据模型定义.h"
#include <string>
#include <vector>

std::string validateRecordLocked(const AppContext& ctx, const TableMeta& m, const std::string& editId,
                                 const std::vector<std::string>& vals);
std::string fieldHint(const std::string& tableKey, size_t idx);
std::vector<std::string> fieldOptionsLocked(const AppContext& ctx, const std::string& tableKey,
                                            size_t idx, const std::string& curVal);
