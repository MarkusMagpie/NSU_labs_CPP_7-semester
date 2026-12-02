#pragma once

#include <bank/BankState.hpp>

// зарегистрировать заявку существующего клиента и вывести подтверждение
void requestCreditCard(BankState& bank,
    unsigned long long clientId,
    const char* operation,
    DateTime operationTime);

// получить карту по ранее поданной заявке; false означает отказ клиенту
bool getCreditCard(BankState& bank,
    unsigned long long clientId,
    const char* operation,
    DateTime arrivalTime, // время прихода клиента; используется для проверки срока заявки
    DateTime operationTime);
