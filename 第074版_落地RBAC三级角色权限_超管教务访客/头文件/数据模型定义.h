#pragma once
#include <ctime>
#include <string>
#include <vector>

struct TableMeta {
    std::string key;
    std::string title;
    std::string addLabel;
    std::vector<std::string> fields;
};

struct Table {
    std::vector<std::vector<std::string>> rows; // [0]=id, [1..n]=fields
    int nextId = 1;
};

struct RowFilter {
    std::string kw;
    std::string cls;
    std::string gender;
};

struct SessionInfo {
    std::string user;
    std::string role = "superadmin";
    std::string csrfToken;
    std::time_t createdAt = 0;
    std::time_t lastActive = 0;
};

extern const char* APP_VERSION;

const std::vector<TableMeta>& getMetas();
const TableMeta* findMeta(const std::string& key);
std::string normalizeClassKey(const std::string& raw);
bool roleCanWrite(const std::string& role);
bool roleCanManageAdmins(const std::string& role);
