#pragma once

#include <tables/Table.hpp>
#include <tables/WorkPlaceTable.hpp>

// состояние отдельного рабочего места
struct WorkPlaceState {
    WorkPlaceType type; // тип рабочего места
    unsigned long long number; // номер места среди мест данного type; начиная с 1
    bool busy = false; // занято ли место (обслуживанием)?
};

using WorkPlaceStateTable = Table<WorkPlaceState>;

// cоздать отдельные места по начальной таблице workPlaces
void initializeWorkPlaceStates(const WorkPlaceTable& workPlaces, WorkPlaceStateTable& states);
