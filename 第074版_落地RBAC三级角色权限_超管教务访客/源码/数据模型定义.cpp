#include "数据模型定义.h"

const char* APP_VERSION = "v074";

const std::vector<TableMeta>& getMetas() {
    static const std::vector<TableMeta> m = {
        {"admins",    "管理员信息", "添加管理员",   {"用户名", "密码", "角色"}},
        {"students",  "学生信息",   "添加学生信息", {"学号", "姓名", "性别", "年龄", "班级", "联系电话"}},
        {"classes",   "班级信息",   "添加班级信息", {"班级号", "班级名称", "班主任", "班级人数"}},
        {"scores",    "成绩信息",   "添加成绩信息", {"学号", "姓名", "课程", "成绩"}},
        {"courses",   "课程信息",   "添加课程信息", {"课程名称", "授课教师", "上课时间", "学分"}},
        {"dorms",     "宿舍信息",   "添加宿舍信息", {"楼栋", "房间号", "床位数", "入住人数"}},
        {"tasks",     "任务安排",   "添加任务",     {"任务名称", "截止日期", "状态", "负责人"}},
        {"docs",      "资料信息",   "添加资料",     {"资料名称", "类型", "上传人", "上传日期"}},
        {"feedbacks", "意见反馈",   "添加反馈",     {"反馈内容", "提交人", "提交日期"}},
    };
    return m;
}

const TableMeta* findMeta(const std::string& key) {
    for (const auto& m : getMetas()) {
        if (m.key == key) return &m;
    }
    return nullptr;
}

std::string normalizeClassKey(const std::string& raw) {
    std::string s = raw;
    auto repl = [&](const std::string& from, const std::string& to) {
        size_t pos = 0;
        while ((pos = s.find(from, pos)) != std::string::npos) {
            s.replace(pos, from.size(), to);
            pos += to.size();
        }
    };
    repl("计算机科学与技术", "计科");
    repl("软件工程", "软工");
    repl(" ", "");
    return s;
}

bool roleCanWrite(const std::string& role) {
    return role != "viewer";
}

bool roleCanManageAdmins(const std::string& role) {
    return role == "superadmin" || role.empty();
}
