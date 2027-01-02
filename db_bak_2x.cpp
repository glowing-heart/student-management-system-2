#include "文本数据库存储.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

TextFileStorage::TextFileStorage(const std::string& dataDir)
    : dataDir_(dataDir.empty() ? "data" : dataDir),
      dbFile_(dataDir_ + "/stu.db"),
      tmpFile_(dataDir_ + "/stu.db.tmp"),
      bakFile_(dataDir_ + "/stu.db.bak") {}

std::string TextFileStorage::sanitizeCell(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '|') out.push_back('/');
        else if (c == '\r' || c == '\n') out.push_back(' ');
        else out.push_back(c);
    }
    return out;
}

bool TextFileStorage::save(const std::map<std::string, Table>& tables) {
    CreateDirectoryA(dataDir_.c_str(), nullptr);
    std::ofstream f(tmpFile_, std::ios::binary | std::ios::trunc);
    if (!f.is_open()) return false;
    for (const auto& m : getMetas()) {
        auto it = tables.find(m.key);
        f << "[" << m.key << "]\n";
        if (it == tables.end()) {
            f << "#next=1\n";
            continue;
        }
        f << "#next=" << it->second.nextId << "\n";
        for (const auto& row : it->second.rows) {
            for (size_t i = 0; i < row.size(); ++i) {
                if (i) f << "|";
                f << sanitizeCell(row[i]);
            }
            f << "\n";
        }
    }
    f.flush();
    bool ok = f.good();
    f.close();
    if (!ok) {
        std::remove(tmpFile_.c_str());
        return false;
    }
    if (GetFileAttributesA(dbFile_.c_str()) != INVALID_FILE_ATTRIBUTES) {
        CopyFileA(dbFile_.c_str(), bakFile_.c_str(), FALSE);
    }
    return MoveFileExA(tmpFile_.c_str(), dbFile_.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

bool TextFileStorage::load(std::map<std::string, Table>& tables) {
    std::ifstream f(dbFile_, std::ios::binary);
    if (!f.is_open()) return false;
    tables.clear();
    std::string line, sec;
    bool firstLine = true;
    while (std::getline(f, line)) {
        if (firstLine) {
            firstLine = false;
            if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF &&
                static_cast<unsigned char>(line[1]) == 0xBB &&
                static_cast<unsigned char>(line[2]) == 0xBF) {
                line.erase(0, 3);
            }
        }
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line.front() == '[' && line.back() == ']') {
            sec = line.substr(1, line.size() - 2);
            continue;
        }
        if (line.rfind("#next=", 0) == 0 && !sec.empty()) {
            int n = std::atoi(line.substr(6).c_str());
            if (n > 0) tables[sec].nextId = n;
            continue;
        }
        if (sec.empty()) continue;
        std::vector<std::string> row;
        size_t start = 0;
        while (true) {
            size_t bar = line.find('|', start);
            if (bar == std::string::npos) {
                row.push_back(line.substr(start));
                break;
            }
            row.push_back(line.substr(start, bar - start));
            start = bar + 1;
        }
        if (!row.empty()) {
            int rid = std::atoi(row[0].c_str());
            if (rid >= tables[sec].nextId) tables[sec].nextId = rid + 1;
            tables[sec].rows.push_back(row);
        }
    }
    return true;
}

bool TextFileStorage::recoverFromBackup(std::map<std::string, Table>& tables) {
    if (!hasBackup()) return false;
    CopyFileA(bakFile_.c_str(), dbFile_.c_str(), FALSE);
    return load(tables);
}

std::string TextFileStorage::readRawSnapshot() const {
    std::ifstream f(dbFile_, std::ios::binary);
    if (!f.is_open()) return "";
    std::ostringstream oss;
    oss << f.rdbuf();
    return oss.str();
}

size_t TextFileStorage::databaseSizeBytes() const {
    std::ifstream f(dbFile_, std::ios::binary | std::ios::ate);
    if (!f.is_open()) return 0;
    std::streamoff sz = f.tellg();
    return sz > 0 ? static_cast<size_t>(sz) : 0;
}

bool TextFileStorage::hasBackup() const {
    return GetFileAttributesA(bakFile_.c_str()) != INVALID_FILE_ATTRIBUTES;
}
