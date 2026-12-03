#pragma once

#include <bank/BankState.hpp>

// открыть вклад существующему клиенту
bool makeDeposit(BankState& bank,
    unsigned long long clientId,
    const char* operation,
    DateTime operationTime);
