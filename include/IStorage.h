#pragma once
#include <map>
#include <string>

// Armazenamento de arquivos de texto. Os gerenciadores só conhecem esta interface,
// então rodam na placa (LittleFsStorage), no PC (FileStorage) e nos testes (MemoryStorage).
class IStorage {
public:
    virtual ~IStorage() {}
    virtual bool write(const std::string &path, const std::string &data) = 0;
    // Retorna false se o arquivo não existe ou não pôde ser lido
    virtual bool read(const std::string &path, std::string &out) = 0;
};

// Arquivos em memória, para testes
class MemoryStorage : public IStorage {
public:
    std::map<std::string, std::string> files;

    bool write(const std::string &path, const std::string &data) override {
        files[path] = data;
        return true;
    }

    bool read(const std::string &path, std::string &out) override {
        std::map<std::string, std::string>::const_iterator it = files.find(path);
        if (it == files.end()) return false;
        out = it->second;
        return true;
    }
};
