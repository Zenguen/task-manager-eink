#pragma once
#include "Event.h"
#include "IStorage.h"
#include "Log.h"
#include <ArduinoJson.h>
#include <algorithm>
#include <utility>
#include <vector>
#include <string>

class EventManager {
private:
    IStorage &storage;
    std::vector<Event> events;
    uint32_t nextId = 1;
    const char *filePath = "/events.json";

public:
    explicit EventManager(IStorage &s) : storage(s) {}

    uint32_t addEvent(const std::string &title, SimpleDate date, bool isAnnual = false) {
        events.emplace_back(nextId, title, date, isAnnual);
        uint32_t createdId = nextId++;
        saveToFile();
        return createdId;
    }

    // Troca título e data; o tipo (evento ou aniversário) fica como está
    bool updateEvent(uint32_t id, const std::string &title, SimpleDate date) {
        for (auto &e : events) {
            if (e.id == id) {
                e.title = title;
                e.targetDate = date;
                saveToFile();
                return true;
            }
        }
        return false;
    }

    bool deleteEvent(uint32_t id) {
        for (auto it = events.begin(); it != events.end(); ++it) {
            if (it->id == id) {
                events.erase(it);
                saveToFile();
                return true;
            }
        }
        return false;
    }

    // Apaga todos os itens e reinicia a numeração dos IDs
    bool clear() {
        events.clear();
        nextId = 1;
        return saveToFile();
    }

    bool saveToFile() {
        JsonDocument doc;
        JsonArray array = doc.to<JsonArray>();

        for (const auto &e : events) {
            JsonObject obj = array.add<JsonObject>();
            obj["id"] = e.id;
            obj["title"] = e.title;
            
            // Salvando a data de forma estruturada
            obj["year"] = e.targetDate.year;
            obj["month"] = e.targetDate.month;
            obj["day"] = e.targetDate.day;
            obj["annual"] = e.annual;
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
            LOGF("[EVENT] Falha ao desserializar JSON: %s\n", error.c_str());
            return false;
        }

        events.clear();
        uint32_t highestId = 0;

        for (JsonObject obj : doc.as<JsonArray>()) {
            uint32_t id = obj["id"];
            std::string title = obj["title"].as<std::string>();
            int y = obj["year"];
            int m = obj["month"];
            int d = obj["day"];
            bool annual = obj["annual"] | false;

            events.emplace_back(id, title, SimpleDate(y, m, d), annual);
            if (id > highestId) highestId = id;
        }

        nextId = highestId + 1;
        LOGF("[EVENT] %u eventos carregados.\n", (unsigned)events.size());
        return true;
    }

    // Próxima data em que o evento acontece, vista a partir de "today".
    // Evento único: a própria data. Aniversário (annual): este ano, ou o próximo se já passou.
    // Aniversário em 29/02 cai em 28/02 nos anos que não são bissextos.
    static SimpleDate nextOccurrence(const Event &e, const SimpleDate &today) {
        if (!e.annual) return e.targetDate;
        SimpleDate d = onYear(e.targetDate, today.year);
        if (d.toTotalDays() < today.toTotalDays()) d = onYear(e.targetDate, today.year + 1);
        return d;
    }

    // Dias até o evento (negativo = já passou; aniversários nunca são negativos)
    static long daysUntil(const Event &e, const SimpleDate &today) {
        return nextOccurrence(e, today).toTotalDays() - today.toTotalDays();
    }

    // Eventos ordenados: próximos primeiro (mais perto -> mais longe), depois os que já passaram
    // (mais recente -> mais antigo). Cada item traz os dias até o evento.
    typedef std::pair<long, const Event *> DatedEvent;
    std::vector<DatedEvent> sortedByProximity(const SimpleDate &today) const {
        std::vector<DatedEvent> list;
        for (const auto &e : events) list.push_back(DatedEvent(daysUntil(e, today), &e));
        std::stable_sort(list.begin(), list.end(), [](const DatedEvent &a, const DatedEvent &b) {
            bool fa = a.first >= 0, fb = b.first >= 0;
            if (fa != fb) return fa;
            return fa ? a.first < b.first : a.first > b.first;
        });
        return list;
    }

    const std::vector<Event>& getEvents() const {
        return events;
    }

    size_t count() const {
        return events.size();
    }

private:
    static SimpleDate onYear(const SimpleDate &d, int year) {
        int day = d.day;
        int last = SimpleDate::daysInMonth(year, d.month);
        if (day > last) day = last;  // 29/02 -> 28/02
        return SimpleDate(year, d.month, day);
    }
};