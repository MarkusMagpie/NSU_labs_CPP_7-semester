#pragma once

#include <bank/BankState.hpp>

// пополнить счет существующего клиента
bool topUpAccount(BankState& bank,
    unsigned long long clientId, // номер клиента пришедшего в кассу
    const char* operation, // строка с операцией
    DateTime operationTime); // время завершения услуги
