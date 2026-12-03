#pragma once

#include <bank/BankState.hpp>

// выдать займ существующему клиенту; false означает отказ клиенту
bool getLoan(BankState& bank,
    unsigned long long clientId,
    const char* operation,
    DateTime operationTime);
