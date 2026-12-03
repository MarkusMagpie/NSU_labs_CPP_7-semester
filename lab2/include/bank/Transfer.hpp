#pragma once

#include <types/ComplexTypes.hpp>

// результат попытки перевода денег
enum class TransferResult {
    Success,
    SameAccount,
    DifferentCurrencies,
    InvalidTime,
    InvalidAmount,
    InvalidBalance,
    InsufficientFunds,
    AmountOutOfRange,
    LogError
};

// правило проверки баланса - разрешено ли списание если после него баланс отправителя станет отрицательным?
enum class OverdraftPolicy {
    Disallow,
    Allow
};

/**
 *
 * @param from счет с которого списываем
 * @param to счет на который зачисляем
 * @param amount сумма перевода
 * @param timestamp дата и время для журнала
 * @param overdraft разрешать ли отрицательный баланс отправителя (from)
 */
TransferResult transfer(Account& from, Account& to, Money amount, DateTime timestamp,
    OverdraftPolicy overdraft = OverdraftPolicy::Disallow);

// зачислить наличные на счет и записать пополнение в журнал
TransferResult depositCash(Account& account, Money amount, DateTime timestamp);

// снять наличные без тарифа
TransferResult withdrawCash(Account& account, Money amount, DateTime timestamp);

// снять наличные и перевести тариф на лицевой счет банка
/*
1 cчет клиента -> наличные клиенту
2 cчет клиента -> лицевой счет банка (тариф)
*/
TransferResult withdrawCashWithFee(Account& account, Account& bankAccount,
    Money amount, Money fee, 
    DateTime timestamp);

// удержать тариф и выдать остаток при закрытии счета
/*
1 удерживает тариф в пользу банка
2 выдает оставшиеся деньги клиенту
3 обнуляет баланс закрываемого счета
*/
TransferResult settleAccountClosure(Account& account, // закрываемый счет клиента
    Account& bankAccount, 
    Money fee, 
    DateTime timestamp, 
    Money& payout);

// принять продаваемую валюту и выдать покупаемую при обмене наличных
/* soldAccount + soldAmount; boughtAccount - boughtAmount*/
TransferResult exchangeCash(Account& soldAccount, Account& boughtAccount,
    Money soldAmount, Money boughtAmount, DateTime timestamp);

// выдать займ наличными и принять отдельно уплаченный клиентом тариф
TransferResult issueLoanCash(Account& bankAccount, Money amount, Money fee, DateTime timestamp);
