#pragma once

#include <types/Money.hpp>


/*
Лог транзакций (order book) - данные о происходящих в банке движениях средств. Требуется выводить
любое движение средств в банке в данный лог транзакций. 
*/
namespace OrderBook {
    // логгирование перевода со счета на счет
    bool logTransfer(DateTime timestamp, unsigned long long fromId, unsigned long long toId, const MoneyParts& amount);
    // логгирование пополнения счета
    bool logDeposit(DateTime timestamp, unsigned long long accountId, const MoneyParts& amount);
    // логирование снятия средств со счета
    bool logWithdrawal(DateTime timestamp, unsigned long long accountId, const MoneyParts& amount);
};
