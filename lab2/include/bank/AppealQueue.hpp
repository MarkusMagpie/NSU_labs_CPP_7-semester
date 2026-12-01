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
        std::unique_ptr<PersonalAppealState> appeal; // данные посетителя, его операции и их текущие состояния
        WorkPlaceType requiredWorkPlace{}; // тип рабочего места на которое он ожидает назначения
        unsigned long long operationIndex = 0; // индекс ожидающей операции в массиве операций обращения
    };
    std::unique_ptr<Entry[]> entries_;
    std::size_t head_ = 0; // индекс первого ожидающего обращения
    std::size_t size_ = 0;
public:
    static constexpr std::size_t capacity = 1e5;

    AppealQueue();

    // положить обращение appeal в очередь личных обращений 
    EnqueueAppealResult enqueue(std::unique_ptr<PersonalAppealState>& appeal, ClientType clientType); 
    // забрать первое подходящее ожидающее личное обращение из очереди и назначить ему свободное рабочее место
    WorkPlaceAssignment assignNext(WorkPlaceState& workPlace);
    // забрать первое ожидающее обращение без назначения рабочего места
    std::unique_ptr<PersonalAppealState> takeNext();
    std::size_t size() const;
};
