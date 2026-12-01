#pragma once

#include <cstddef>
#include <memory>

#include <bank/PersonalAppealState.hpp>
#include <bank/WorkPlaceState.hpp>

enum class EnqueueAppealResult {
    Success,
    Full,
    InvalidAppeal,
    UnsupportedClient,
    UnsupportedOperation
};

struct WorkPlaceAssignment {
    WorkPlaceState* workPlace = nullptr;
    std::unique_ptr<PersonalAppealState> appeal;
    unsigned long long operationIndex = 0;
    DateTime startTime{}; // начало текущей операции
    DateTime finishTime{}; // предполагаемое завершение текущей операции
};

// очередь личных обращений
class AppealQueue {
private:
    // одна запись в очереди личных обращений
    struct Entry {
        std::unique_ptr<PersonalAppealState> appeal; // ожидающее обращение
        WorkPlaceType requiredWorkPlace{}; // тип рабочего места которое ему сейчас требуется
        unsigned long long operationIndex = 0; // индекс ожидающей операции внутри обращения
    };
    std::unique_ptr<Entry[]> entries_;
    std::size_t size_ = 0;
public:
    static constexpr std::size_t capacity = 1e5;

    AppealQueue();

    // передть владение обращением appeal в очереди личных обращением
    EnqueueAppealResult enqueue(std::unique_ptr<PersonalAppealState>& appeal, ClientType clientType);
    // назначить первое ожидающее обращение подходящее СВОБОДНОМУ рабочему месту
    WorkPlaceAssignment assignNext(WorkPlaceState& workPlace);
    std::size_t size() const;
};
