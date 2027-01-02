#pragma once
#include <string>
#include <map>
extern std::map<std::string, std::string> g_sessions;
std::string createSession(const std::string& user);
std::string getUserByCookie(const std::string& cookieHeader);
