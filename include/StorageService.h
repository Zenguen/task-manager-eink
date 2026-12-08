#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include "IStorage.h"

// LittleFS na partição "spiffs" da placa
class LittleFsStorage : public IStorage {
public:
    static bool init() {
        // Inicializa o sistema de arquivos; formata automaticamente se for a primeira execução
        if (!LittleFS.begin(true)) {
            Serial.println("[STORAGE] Erro ao montar LittleFS!");
            return false;
        }
        Serial.println("[STORAGE] LittleFS montado com sucesso.");
        return true;
    }

    bool write(const std::string &path, const std::string &data) override {
        File file = LittleFS.open(path.c_str(), "w");
        if (!file) {
            Serial.printf("[STORAGE] Falha ao abrir %s para escrita.\n", path.c_str());
            return false;
        }
        size_t written = file.write(reinterpret_cast<const uint8_t *>(data.data()), data.size());
        file.close();
        return written == data.size();
    }

    bool read(const std::string &path, std::string &out) override {
        if (!LittleFS.exists(path.c_str())) return false;
        File file = LittleFS.open(path.c_str(), "r");
        if (!file) {
            Serial.printf("[STORAGE] Falha ao abrir %s para leitura.\n", path.c_str());
            return false;
        }
        out.clear();
        out.reserve(file.size());
        uint8_t buf[256];
        while (file.available()) {
            size_t n = file.read(buf, sizeof(buf));
            if (n == 0) break;
            out.append(reinterpret_cast<const char *>(buf), n);
        }
        file.close();
        return true;
    }
};
