#pragma once

#include <bank/BankState.hpp>

// снять средства со счета существующего клиента; false означает отказ клиенту
bool withdrawFunds(BankState& bank,
    unsigned long long clientId,
    const char* operation,
    DateTime operationTime);
