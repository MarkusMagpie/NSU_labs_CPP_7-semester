#pragma once

#include <tables/Table.hpp>
#include <tables/WorkPlaceTable.hpp>

// состояние отдельного рабочего места
struct WorkPlaceState {
    WorkPlaceType type; // тип рабочего места
    unsigned long long number; // номер места среди мест данного type; начиная с 1
    bool busy = false; // занято ли место (обслуживанием)?
    unsigned long long servedToday = 0; // сколько посетителей завершили обслуживание на этом месте за день?
};

using WorkPlaceStateTable = Table<WorkPlaceState>;

// cоздать отдельные места по начальной таблице workPlaces
void initializeWorkPlaceStates(const WorkPlaceTable& workPlaces, WorkPlaceStateTable& states);

// вывести дневную статистику каждого отдельного рабочего места
void printWorkPlaceDailyStats(const WorkPlaceStateTable& states, Date date);
