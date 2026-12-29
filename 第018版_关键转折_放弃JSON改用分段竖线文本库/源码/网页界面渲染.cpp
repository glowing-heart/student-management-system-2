#include "网页界面渲染.h"
#include "内存数据仓库.h"
#include <sstream>

std::string renderStudentTableHtml() {
    std::ostringstream h;
    h << "<!DOCTYPE html><html><meta charset='utf-8'><body>"
      << "<h2>学生列表 v016</h2><table border='1'><tr><th>ID</th><th>姓名</th><th>班级</th></tr>";
    for (const auto& s : g_students) {
        // BUG(v016): 1) 直接拼接用户输入未做 HTML 转义，姓名填 <script>alert(1)</script> 触发 XSS!
        //            2) 漏写了 </tr> 闭合标签，复杂嵌套时表格排版错乱
        h << "<tr><td>" << s.id << "<td>" << s.name << "</td><td>" << s.cls << "</td>";
    }
    h << "</table></body></html>";
    return h.str();
}
