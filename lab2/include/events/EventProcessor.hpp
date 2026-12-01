#pragma once

#include <bank/BankState.hpp>
#include <events/Event.hpp>

// применение события event к состоянию банка
void processEvent(BankState& bank, Event& event);
// после конца входных данных завершить уже назначенные услуги
void finishPendingServices(BankState& bank);
