#pragma once

#include <types/BasicTypes.hpp>

enum class EventType {
    StartOfBankDay,
    EndOfBankDay
};

struct Event {
    DateTime timestamp;
    EventType type;
};
