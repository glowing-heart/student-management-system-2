#include "网页界面渲染.h"
#include <sstream>
#include <cstdlib>

std::string renderHome() {
    std::ostringstream h;
    h << "<!DOCTYPE html><html><meta charset='utf-8'><body><h2>学生信息管理系统 v021</h2><ul>";
    for (const auto& m : getMetas()) {
        h << "<li><a href='/list?t=" << m.key << "'>" << m.title << " (" << g_tables[m.key].rows.size() << ")</a></li>";
    }
    h << "</ul></body></html>";
    return h.str();
}

std::string renderTablePage(const TableMeta& m, const std::string& kw) {
    const Table& t = g_tables[m.key];
    std::ostringstream h;
    h << "<!DOCTYPE html><html><meta charset='utf-8'><body><h2>" << m.title << "</h2>"
      << "<form method='get' action='/list'><input type='hidden' name='t' value='" << m.key
      << "'><input name='kw' value='" << kw << "'><button>搜索</button></form>"
      << "<table border='1'><tr><th>ID</th>";
    for (const auto& f : m.fields) h << "<th>" << f << "</th>";
    h << "<th>操作</th></tr>";
    for (const auto& row : t.rows) {
        h << "<tr>";
        for (const auto& c : row) h << "<td>" << c << "</td>";
        h << "<td><a href='/del?t=" << m.key << "&id=" << row[0] << "'>删除</a></td></tr>";
    }
    h << "</table></body></html>";
    return h.str();
}
