#pragma once
#include "数据模型定义.h"
#include "存储层抽象接口.h"
#include <map>
#include <string>

class TextFileStorage : public IStorageBackend {
public:
    explicit TextFileStorage(const std::string& dataDir = "data");
    bool save(const std::map<std::string, Table>& tables) override;
    bool load(std::map<std::string, Table>& tables) override;
    bool recoverFromBackup(std::map<std::string, Table>& tables) override;
    std::string readRawSnapshot() const override;
    size_t databaseSizeBytes() const override;
    bool hasBackup() const override;

    static std::string sanitizeCell(const std::string& s);

private:
    std::string dataDir_;
    std::string dbFile_;
    std::string tmpFile_;
    std::string bakFile_;
};
