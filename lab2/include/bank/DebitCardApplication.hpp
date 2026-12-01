#pragma once

#include <bank/BankState.hpp>

// зарегистрировать заявку существующего клиента и вывести подтверждение
void requestDebitCard(BankState& bank, 
    unsigned long long clientId, 
    const char* operation, 
    DateTime operationTime);
