#pragma once
#include "数据模型定义.h"
#include <map>
#include <string>

class IStorageBackend {
public:
    virtual ~IStorageBackend() = default;
    virtual bool save(const std::map<std::string, Table>& tables) = 0;
    virtual bool load(std::map<std::string, Table>& tables) = 0;
    virtual bool recoverFromBackup(std::map<std::string, Table>& tables) = 0;
    virtual std::string readRawSnapshot() const = 0;
    virtual size_t databaseSizeBytes() const = 0;
    virtual bool hasBackup() const = 0;
};
