#include "表单数据校验.h"
#include <cstdlib>

static bool isAllDigits(const std::string& s) {
    if (s.empty()) return false;
    for (unsigned char c : s) if (c < '0' || c > '9') return false;
    return true;
}

static bool isAlnumDash(const std::string& s) {
    if (s.empty()) return false;
    for (unsigned char c : s) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_'))
            return false;
    }
    return true;
}

static bool parseDoubleStrict(const std::string& s, double& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    out = std::strtod(s.c_str(), &end);
    return end && *end == '\0';
}

std::string validateRecordLocked(const AppContext& ctx, const TableMeta& m, const std::string& editId,
                                 const std::vector<std::string>& vals) {
    if (vals.size() < m.fields.size()) return "表单字段不完整";
    for (const auto& v : vals) {
        if (v.size() > 512) return "单字段长度不能超过 512 字节";
    }
    if (m.key == "admins") {
        if (vals[0].size() < 2 || vals[0].size() > 30) return "用户名长度需为 2-30 位";
        if (editId.empty() && vals[1].size() < 3) return "新增管理员密码至少 3 位";
        if (!editId.empty() && !vals[1].empty() && vals[1].size() < 3) return "修改密码长度至少 3 位";
        auto it = ctx.tables.find("admins");
        if (it != ctx.tables.end()) {
            for (const auto& r : it->second.rows) {
                if (r[0] != editId && r.size() > 1 && r[1] == vals[0]) return "该管理员用户名已存在";
            }
        }
        return "";
    }
    if (m.key == "students") {
        if (vals[0].size() < 4 || vals[0].size() > 20 || !isAlnumDash(vals[0])) return "学号需为 4-20 位字母或数字";
        auto it = ctx.tables.find("students");
        if (it != ctx.tables.end()) {
            for (const auto& r : it->second.rows) {
                if (r[0] != editId && r.size() > 1 && r[1] == vals[0]) return "学号已存在，请勿重复录入";
            }
        }
        if (vals[1].empty()) return "姓名不能为空";
        if (vals[2] != "男" && vals[2] != "女") return "性别只能填写 男 或 女";
        if (!isAllDigits(vals[3])) return "年龄必须是整数";
        int age = std::atoi(vals[3].c_str());
        if (age < 10 || age > 100) return "年龄必须在 10-100 岁之间";
        if (vals[4].empty()) return "班级不能为空";
        if (!vals[5].empty() && (vals[5].size() < 7 || vals[5].size() > 20)) return "联系电话格式不正确";
        return "";
    }
    if (m.key == "classes") {
        if (vals[0].empty() || vals[1].empty()) return "班级号和班级名称不能为空";
        if (!isAllDigits(vals[3])) return "班级人数必须为非负整数";
        return "";
    }
    if (m.key == "scores") {
        if (vals[0].empty() || vals[2].empty()) return "学号和课程不能为空";
        bool foundStu = false;
        auto sit = ctx.tables.find("students");
        if (sit != ctx.tables.end()) {
            for (const auto& r : sit->second.rows) if (r.size() > 1 && r[1] == vals[0]) { foundStu = true; break; }
        }
        if (!foundStu) return "学号 " + vals[0] + " 在学生表中不存在";
        double sc = 0;
        if (!parseDoubleStrict(vals[3], sc) || sc < 0.0 || sc > 100.0) return "成绩必须为 0-100 之间的数字";
        return "";
    }
    if (m.key == "courses") {
        if (vals[0].empty()) return "课程名称不能为空";
        double cr = 0;
        if (!parseDoubleStrict(vals[3], cr) || cr < 0.0 || cr > 20.0) return "学分必须为 0-20 之间的数字";
        return "";
    }
    if (m.key == "dorms") {
        if (vals[0].empty() || vals[1].empty()) return "楼栋和房间号不能为空";
        if (!isAllDigits(vals[2]) || !isAllDigits(vals[3])) return "床位数和入住人数必须为非负整数";
        if (std::atoi(vals[3].c_str()) > std::atoi(vals[2].c_str())) return "入住人数不能超过床位数";
        return "";
    }
    if (vals[0].empty()) return m.fields[0] + "不能为空";
    return "";
}

std::string fieldHint(const std::string& tableKey, size_t idx) {
    if (tableKey == "students" && idx == 0) return "4-20位字母或数字，唯一";
    if (tableKey == "students" && idx == 3) return "10-100整数";
    if (tableKey == "scores" && idx == 3) return "0-100数字";
    if (tableKey == "courses" && idx == 3) return "0-20学分";
    if (tableKey == "tasks" && idx == 1) return "格式 YYYY-MM-DD";
    if (tableKey == "admins" && idx == 1) return "编辑留空表示不修改";
    if (tableKey == "admins" && idx == 2) return "superadmin / teacher / viewer";
    return "";
}

std::vector<std::string> fieldOptionsLocked(const AppContext& ctx, const std::string& tableKey,
                                            size_t idx, const std::string& curVal) {
    std::vector<std::string> opts;
    if (tableKey == "students" && idx == 2) {
        opts = {"男", "女"};
    } else if (tableKey == "students" && idx == 4) {
        auto it = ctx.tables.find("classes");
        if (it != ctx.tables.end()) {
            for (const auto& r : it->second.rows) if (r.size() > 2 && !r[2].empty()) opts.push_back(r[2]);
        }
    } else if (tableKey == "scores" && idx == 0) {
        auto it = ctx.tables.find("students");
        if (it != ctx.tables.end()) {
            for (const auto& r : it->second.rows) if (r.size() > 1 && !r[1].empty()) opts.push_back(r[1]);
        }
    } else if (tableKey == "tasks" && idx == 2) {
        opts = {"未开始", "进行中", "已完成"};
    } else if (tableKey == "admins" && idx == 2) {
        opts = {"superadmin", "teacher", "viewer"};
    }
    if (!opts.empty() && !curVal.empty()) {
        bool exists = false;
        for (const auto& o : opts) if (o == curVal) { exists = true; break; }
        if (!exists) opts.insert(opts.begin(), curVal);
    }
    return opts;
}
