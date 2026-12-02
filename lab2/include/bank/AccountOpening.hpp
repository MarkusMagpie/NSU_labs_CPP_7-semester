#pragma once

#include <bank/BankState.hpp>

// открыть счет существующему клиенту; false означает отказ клиенту
bool createAccount(BankState& bank,
    unsigned long long clientId,
    const char* operation,
    DateTime operationTime);
