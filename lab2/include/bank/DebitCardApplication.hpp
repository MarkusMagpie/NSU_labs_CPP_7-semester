#pragma once

#include <bank/BankState.hpp>

// зарегистрировать заявку существующего клиента и вывести подтверждение
void requestDebitCard(BankState& bank, 
    unsigned long long clientId, 
    const char* operation, 
    DateTime operationTime);

// получить карту по ранее поданной заявке
bool getDebitCard(BankState& bank, 
    unsigned long long clientId, 
    const char* operation,
    DateTime arrivalTime, 
    DateTime operationTime);
