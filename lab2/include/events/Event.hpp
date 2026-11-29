#pragma once

#include <memory>

#include <types/BasicTypes.hpp>

enum class EventType {
    StartOfBankDay,
    EndOfBankDay,
    PersonalAppeal
};

// хранит операцию как строку из входных данных, без разбора параметров
struct AppealOperation {
    char text[1024]{};
};

struct PersonalAppeal {
    char name[100]{}; // ФИО или название организации
    char clientKind[100]{}; // "Individual" или "Legal Entity"
    unsigned long long operationCount = 0;
    std::unique_ptr<AppealOperation[]> operations;
};

struct Event {
    DateTime timestamp;
    EventType type;
    PersonalAppeal personalAppeal;
};
