#include "通用工具函数.h"
#include <cstdlib>

std::string urlDecode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        // BUG(v013): 1) 忘记把表单中的 '+' 还原成空格
        //            2) 遇到末尾残缺 '%' (例如 "abc%2") 未判断 i + 2 < s.size()，substr/stoi 直接越界抛异常崩溃!
        if (s[i] == '%') {
            std::string hex = s.substr(i + 1, 2);
            char ch = (char)std::stoi(hex, nullptr, 16);
            out.push_back(ch);
            i += 2;
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}
