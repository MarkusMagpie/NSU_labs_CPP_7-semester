#pragma once

#include <bank/BankState.hpp>
#include <events/Event.hpp>

// применение события к состоянию банка
void processEvent(BankState& bank, const Event& event);
