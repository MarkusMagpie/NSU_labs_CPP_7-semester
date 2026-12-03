#pragma once

#include <bank/BankState.hpp>

// закрыть счет существующего клиента
bool closeAccount(BankState& bank,
    unsigned long long clientId,
    const char* operation,
    DateTime operationTime);
