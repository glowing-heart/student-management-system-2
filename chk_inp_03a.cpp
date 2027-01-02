#include "表单数据校验.h"
#include <cstdlib>

std::string validateFormBasic(const std::string& tableKey, const std::vector<std::string>& fields) {
    if (fields.empty() || fields[0].empty()) return "第一项不能为空";
    if (tableKey == "students" && fields.size() >= 4) {
        int age = std::atoi(fields[3].c_str());
        // BUG(v027): 边界写成 <= 10 || >= 100，排除了合法的 10 岁和 100 岁
        if (age <= 10 || age >= 100) return "年龄不合法";
    }
    if (tableKey == "scores" && fields.size() >= 4) {
        double v = std::atof(fields[3].c_str());
        if (v < 0 || v > 100) return "成绩必须在 0-100 之间";
    }
    return "";
}
