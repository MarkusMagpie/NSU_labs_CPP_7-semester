#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string>

#include <bank/AccountClosure.hpp>
#include <bank/BalanceInquiry.hpp>
#include <bank/BankLookup.hpp>
#include <bank/Interest.hpp>
#include <bank/Transfer.hpp>
#include <types/Money.hpp>

namespace {
void printRefusal(DateTime time, const char* message) {
    std::printf("%llu # %llu:%llu # %s\n", time.date, time.time.hour, time.time.minute, message);
}
} // namespace

bool closeAccount(BankState& bank,
    unsigned long long clientId,
    const char* operation,
    DateTime operationTime)
{
    // Формат операции: “Close Account # %llu”, номер счета
    unsigned long long accountId = 0;
    int endOffset = 0;
    int fields = std::sscanf(operation, " Close Account # %llu %n", &accountId, &endOffset);
    if (fields != 1 || endOffset == 0 || operation[endOffset] != '\0') {
        throw std::runtime_error(std::string("Некорректная операция Close Account: ") + operation);
    }

    // операция проверки баланса счета accountId для уже установленного клиента банка clientId
    BalanceInquiryResult ownership = inquireBalance(bank, clientId, accountId);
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
        throw std::runtime_error("Закрытие счета с данным происхождением не поддерживается");
    }

    if (account->balance < 0.0) {
        printRefusal(operationTime, "Client error. Negative balance on closure");
        return false;
    }

    Money fee = 0.0;
    if (account->origin == AccountOrigin::CreditCard) {
        // закрытие кредитной карты без долга не тарифицируется
        Credit* credit = nullptr;
        for (std::size_t i = 0; i < bank.clientCredits.size(); ++i) {
            ClientCredit* link = bank.clientCredits.get(i);
            if (link->clientId == clientId && link->accountId == accountId) {
                credit = bank.credits.findById(link->creditId);
                break;
            }
        }
        if (credit == nullptr) throw std::runtime_error("Не найден кредит счета кредитной карты");
        if (credit->loanAmount > account->balance) {
            printRefusal(operationTime, "Credit in action");
            return false;
        }
    } else {
        // Тариф: 1.5% средств оставшихся на счету, но не менее 10 единиц валюты.
        fee = std::max(10.0, roundInterest(account->balance * 0.015));
        if (account->balance < fee) {
            // ТЗ не указывает как удержать минимальный тариф при недостаточном остатке
            printRefusal(operationTime, "Client error. Insufficient funds");
            return false;
        }
    }

    // поиск лицевого счета банка по валюте
    Account* bankAccount = findBankAccountByCurrency(bank, account->currency);
    if (bankAccount == nullptr) throw std::runtime_error("Не найден лицевой счет банка для закрытия счета");
    Money payout = 0.0;
    TransferResult result = settleAccountClosure(*account, *bankAccount, fee, operationTime, payout);
    if (result != TransferResult::Success) {
        throw std::runtime_error("Не удалось закрыть счет, код: " + std::to_string(static_cast<int>(result)));
    }
    account->closed = true;

    std::printf("%llu # %llu:%llu # Account closed %llu # ",
        operationTime.date, operationTime.time.hour, operationTime.time.minute, 
        accountId);
    printMoney(payout);
    std::printf("\n");
    
    return true;
}
