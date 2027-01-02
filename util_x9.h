#pragma once
#include <map>
#include <string>

std::string trim(const std::string& s);
std::string toLower(std::string s);
std::string esc(const std::string& s);
std::string urlDecode(const std::string& s);
std::string urlEncode(const std::string& s);
std::map<std::string, std::string> parseFormBody(const std::string& s);
std::string parseCookie(const std::string& cookieHeader, const std::string& name);
std::string generateSessionToken();
std::string nowDateTime();
std::string nowDateCompact();
