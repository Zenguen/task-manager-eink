#pragma once
#include "Note.h"
#include "IStorage.h"
#include "Log.h"
#include <ArduinoJson.h>
#include <vector>
#include <string>

class NoteManager {
private:
    IStorage &storage;
    std::vector<Note> notes;
    uint32_t nextId = 1;
    const char *filePath = "/notes.json";

public:
    explicit NoteManager(IStorage &s) : storage(s) {}

    uint32_t addNote(const std::string &title, const std::string &content = "") {
        notes.emplace_back(nextId, title, content);
        uint32_t createdId = nextId++;
        saveToFile();
        return createdId;
    }

    bool updateNote(uint32_t id, const std::string &newTitle, const std::string &newContent) {
        for (auto &note : notes) {
            if (note.id == id) {
                note.title = newTitle;
                note.content = newContent;
                saveToFile();
                return true;
            }
        }
        return false;
    }

    bool deleteNote(uint32_t id) {
        for (auto it = notes.begin(); it != notes.end(); ++it) {
            if (it->id == id) {
                notes.erase(it);
                saveToFile();
                return true;
            }
        }
        return false;
    }

    const Note* getNote(uint32_t id) const {
        for (const auto &note : notes) {
            if (note.id == id) return &note;
        }
        return nullptr;
    }

    // Apaga todos os itens e reinicia a numeração dos IDs
    bool clear() {
        notes.clear();
        nextId = 1;
        return saveToFile();
    }

    bool saveToFile() {
        JsonDocument doc;
        JsonArray array = doc.to<JsonArray>();

        for (const auto &note : notes) {
            JsonObject obj = array.add<JsonObject>();
            obj["id"] = note.id;
            obj["title"] = note.title;
            obj["content"] = note.content;
        }

        std::string jsonOutput;
        serializeJson(doc, jsonOutput);
        return storage.write(filePath, jsonOutput);
    }

    bool loadFromFile() {
        std::string jsonInput;
        if (!storage.read(filePath, jsonInput) || jsonInput.empty()) return false;

        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, jsonInput);
        if (error) {
            LOGF("[NOTE] Falha: %s\n", error.c_str());
            return false;
        }

        notes.clear();
        uint32_t highestId = 0;

        for (JsonObject obj : doc.as<JsonArray>()) {
            uint32_t id = obj["id"];
            std::string title = obj["title"].as<std::string>();
            std::string content = obj["content"] | "";

            notes.emplace_back(id, title, content);
            if (id > highestId) highestId = id;
        }

        nextId = highestId + 1;
        LOGF("[NOTE] %u notas carregadas.\n", (unsigned)notes.size());
        return true;
    }

    const std::vector<Note>& getNotes() const { return notes; }
    size_t count() const { return notes.size(); }
};