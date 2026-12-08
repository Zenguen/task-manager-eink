#pragma once
#include <fstream>
#include <sstream>
#include <string>
#include "IStorage.h"

// Arquivos de verdade no PC. O caminho vira prefixo + nome, sem criar pastas
// (funciona igual no Windows e no Linux): com prefixo "sim_", "/tasks.json" vira "sim_tasks.json".
class FileStorage : public IStorage {
public:
    explicit FileStorage(const std::string &prefix) : base(prefix) {}

    bool write(const std::string &path, const std::string &data) override {
        std::ofstream f(full(path).c_str(), std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << data;
        return static_cast<bool>(f);
    }

    bool read(const std::string &path, std::string &out) override {
        std::ifstream f(full(path).c_str(), std::ios::binary);
        if (!f) return false;
        std::ostringstream ss;
        ss << f.rdbuf();
        out = ss.str();
        return true;
    }

private:
    std::string base;
    std::string full(const std::string &path) const {
        return base + (!path.empty() && path[0] == '/' ? path.substr(1) : path);
    }
};
