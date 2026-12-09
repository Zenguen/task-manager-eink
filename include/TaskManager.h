#pragma once
#include "Task.h"
#include "IStorage.h"
#include "Log.h"
#include <ArduinoJson.h>
#include <vector>
#include <string>

class TaskManager {
private:
    IStorage &storage;
    std::vector<Task> tasks;
    uint32_t nextId = 1;
    const char *filePath = "/tasks.json";

public:
    explicit TaskManager(IStorage &s) : storage(s) {}

    uint32_t addTask(const std::string &title, Priority p = Priority::PRIORITY_MEDIUM) {
        tasks.emplace_back(nextId, title, p);
        uint32_t createdId = nextId++;
        saveToFile();
        return createdId;
    }

    bool toggleTask(uint32_t id) {
        for (auto &task : tasks) {
            if (task.id == id) {
                task.completed = !task.completed;
                saveToFile();
                return true;
            }
        }
        return false;
    }

    // Troca o título; marcação e prioridade ficam como estão
    bool renameTask(uint32_t id, const std::string &title) {
        for (auto &task : tasks) {
            if (task.id == id) {
                task.title = title;
                saveToFile();
                return true;
            }
        }
        return false;
    }

    bool setPriority(uint32_t id, Priority p) {
        for (auto &task : tasks) {
            if (task.id == id) {
                task.priority = p;
                saveToFile();
                return true;
            }
        }
        return false;
    }

    bool deleteTask(uint32_t id) {
        for (auto it = tasks.begin(); it != tasks.end(); ++it) {
            if (it->id == id) {
                tasks.erase(it);
                saveToFile();
                return true;
            }
        }
        return false;
    }

    // Apaga todos os itens e reinicia a numeração dos IDs
    bool clear() {
        tasks.clear();
        nextId = 1;
        return saveToFile();
    }

    bool saveToFile() {
        JsonDocument doc;
        JsonArray array = doc.to<JsonArray>();

        for (const auto &task : tasks) {
            JsonObject obj = array.add<JsonObject>();
            obj["id"] = task.id;
            obj["title"] = task.title;
            obj["completed"] = task.completed;
            obj["priority"] = static_cast<int>(task.priority);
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
            LOGF("[TASK] Falha ao desserializar JSON: %s\n", error.c_str());
            return false;
        }

        tasks.clear();
        uint32_t highestId = 0;

        for (JsonObject obj : doc.as<JsonArray>()) {
            uint32_t id = obj["id"];
            std::string title = obj["title"].as<std::string>();
            bool completed = obj["completed"] | false;
            int prioInt = obj["priority"] | static_cast<int>(Priority::PRIORITY_MEDIUM);
            if (prioInt < 0 || prioInt > 2) prioInt = static_cast<int>(Priority::PRIORITY_MEDIUM);

            Task t(id, title, static_cast<Priority>(prioInt));
            t.completed = completed;
            tasks.push_back(t);

            if (id > highestId) highestId = id;
        }

        nextId = highestId + 1;
        LOGF("[TASK] %u tarefas carregadas.\n", (unsigned)tasks.size());
        return true;
    }

    const std::vector<Task>& getTasks() const { return tasks; }
    size_t count() const { return tasks.size(); }
};
