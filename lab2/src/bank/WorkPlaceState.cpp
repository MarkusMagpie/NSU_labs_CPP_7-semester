#include <cstdio>
#include <stdexcept>

#include <bank/WorkPlaceState.hpp>

namespace {
std::size_t typeIndex(WorkPlaceType type) {
    switch (type) {
        case WorkPlaceType::ClientManager: return 0;
        case WorkPlaceType::CashDesk: return 1;
        case WorkPlaceType::CurrencyExchange: return 2;
        case WorkPlaceType::VipClientManager: return 3;
    }

    throw std::invalid_argument("Неизвестный тип рабочего места");
}
} // namespace

void initializeWorkPlaceStates(const WorkPlaceTable& workPlaces, WorkPlaceStateTable& states) {
    if (states.size() != 0) {
        throw std::invalid_argument("Для создания рабочих мест требуется пустая таблица");
    }

    std::size_t total = 0;
    for (std::size_t i = 0; i < workPlaces.size(); ++i) {
        const WorkPlace* workPlace = workPlaces.get(i);
        typeIndex(workPlace->type);
        if (workPlace->count > WorkPlaceStateTable::capacity - total) {
            throw std::runtime_error("Количество рабочих мест превышает вместимость таблицы состояний");
        }
        total += static_cast<std::size_t>(workPlace->count);
    }

    unsigned long long numbers[4]{}; // отдельная нумерация для каждого типа рабочего места WorkPlaceType
    for (std::size_t i = 0; i < workPlaces.size(); ++i) {
        const WorkPlace* workPlace = workPlaces.get(i);
        std::size_t index = typeIndex(workPlace->type);
        for (unsigned long long j = 0; j < workPlace->count; ++j) {
            WorkPlaceState state{
                workPlace->type, 
                ++numbers[index], // номер места среди мест данного type
                false // рабочее место по умолчанию свободно
            };

            if (!states.add(state)) {
                throw std::runtime_error("Таблица состояний рабочих мест заполнена");
            }
        }
    }
}

void printWorkPlaceDailyStats(const WorkPlaceStateTable& states, Date date) {
    for (std::size_t i = 0; i < states.size(); ++i) {
        const WorkPlaceState* workPlace = states.get(i);
        std::printf("%llu # %s # %llu # %llu\n", 
            date, 
            workPlaceTypeToString(workPlace->type), 
            workPlace->number, 
            workPlace->servedToday);
    }
}

void printWorkPlaceAnnualStats(const WorkPlaceStateTable& states, Date date) {
    for (std::size_t i = 0; i < states.size(); ++i) {
        const WorkPlaceState* workPlace = states.get(i);
        std::printf("%llu # %s # %llu # %llu\n",
            date,
            workPlaceTypeToString(workPlace->type),
            workPlace->number,
            workPlace->servedThisYear);
    }
}
