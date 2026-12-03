#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string>

#include <bank/AccountTopUp.hpp>
#include <bank/BalanceInquiry.hpp>
#include <bank/BankLookup.hpp>
#include <bank/Interest.hpp>
#include <bank/Transfer.hpp>
#include <types/Money.hpp>

namespace {
void printRefusal(DateTime time, const char* message) {
    std::printf("%llu # %llu:%llu # %s\n", 
        time.date, time.time.hour, time.time.minute, 
        message);
}
} // namespace



bool topUpAccount(BankState& bank,
    unsigned long long clientId,
    const char* operation,
    DateTime operationTime)
{
    /*
    Формат операции: “Top-up Founds # %llu # %llu.%llu”
    "Top-up Founds # номер счета # сумма"
    */
    unsigned long long accountId = 0;
    unsigned long long whole = 0;
    unsigned long long thousandths = 0;
    int endOffset = 0;
    const int fields = std::sscanf(operation, " Top-up Founds # %llu # %llu.%llu %n",
        &accountId, &whole, &thousandths, &endOffset);
    if (fields != 3 || endOffset == 0 || operation[endOffset] != '\0') {
        throw std::runtime_error(std::string("Некорректная операция Top-up Founds: ") + operation);
    }
    const Money amount = moneyFromParts(whole, thousandths);
    if (amount <= 0.0) {
        throw std::runtime_error("Сумма пополнения должна быть положительной");
    }

    // операция проверки баланса счета accountId для уже установленного клиента банка clientId
    const BalanceInquiryResult ownership = inquireBalance(bank, clientId, accountId);
    if (ownership.status == BalanceInquiryStatus::UnknownAccount) {
        printRefusal(operationTime, "Client error. Unknown account");
        return false;
    }
    if (ownership.status == BalanceInquiryStatus::AccessDenied) {
        printRefusal(operationTime, "Client error. Access denied");
        return false;
    }
    if (ownership.status == BalanceInquiryStatus::AccountClosed) {
        printRefusal(operationTime, "Account closed");
        return false;
    }

    // проверка того какой операцией был создан счет с accountId
    Account* account = bank.accounts.findById(accountId);
    if (account->origin != AccountOrigin::CurrentAccount &&
        account->origin != AccountOrigin::DebitCard &&
        account->origin != AccountOrigin::CreditCard) {
        throw std::runtime_error("Пополнение счета с данным происхождением пока не поддерживается");
    }

    // поиск лицевого счета банка по валюте
    Account* bankAccount = findBankAccountByCurrency(bank, account->currency);
    if (bankAccount == nullptr) throw std::runtime_error("Не найден лицевой счет банка для тарифа");

    // тариф 0.01% но >= 1
    const Money fee = std::max(1.0, roundInterest(amount * 0.0001));

    // 1 - amount зачисляются на счет account
    const TransferResult depositResult = depositCash(*account, amount, operationTime);
    if (depositResult != TransferResult::Success) {
        throw std::runtime_error("Не удалось пополнить счет, код: " + std::to_string(static_cast<int>(depositResult)));
    }
    // 2 - тариф списывается на счет банка
    const TransferResult feeResult = transfer(*account, *bankAccount, fee, operationTime, OverdraftPolicy::Allow);
    if (feeResult != TransferResult::Success) {
        throw std::runtime_error("Не удалось перевести тариф пополнения, код: " + std::to_string(static_cast<int>(feeResult)));
    }

    // Формат вывода: “%llu # %llu:%llu # Fonds Credited %llu # %llu.%llu”
    std::printf("%llu # %llu:%llu # Fonds Credited %llu # ",
        operationTime.date, operationTime.time.hour, operationTime.time.minute, 
        accountId);
    
    printMoney(account->balance);
    std::printf("\n");

    return true;
}
