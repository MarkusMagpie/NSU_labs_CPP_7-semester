#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string>

#include <bank/AccountWithdrawal.hpp>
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



bool withdrawFunds(BankState& bank,
    unsigned long long clientId,
    const char* operation,
    DateTime operationTime)
{
    // Withdraw Funds # номер счета # сумма
    unsigned long long accountId = 0;
    unsigned long long whole = 0;
    unsigned long long thousandths = 0;
    int endOffset = 0;
    const int fields = std::sscanf(operation, " Withdraw Funds # %llu # %llu.%llu %n",
        &accountId, &whole, &thousandths, &endOffset);
    if (fields != 3 || endOffset == 0 || operation[endOffset] != '\0') {
        throw std::runtime_error(std::string("Некорректная операция Withdraw Funds: ") + operation);
    }
    const Money amount = moneyFromParts(whole, thousandths);
    if (amount <= 0.0) throw std::runtime_error("Сумма снятия должна быть положительной");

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
    if (account->origin == AccountOrigin::TermDeposit) {
        const Deposit* deposit = nullptr;
        for (std::size_t i = 0; i < bank.clientAccounts.size(); ++i) {
            const ClientAccount* link = bank.clientAccounts.get(i);
            if (link->clientId == clientId && link->accountId == accountId) {
                deposit = bank.deposits.findById(link->depositId);
                break;
            }
        }
        if (deposit == nullptr) throw std::runtime_error("Не найден срочный вклад для снятия");
        // Срок считаем по датам; по его истечении снятие не тарифицируется.
        if (operationTime.date < deposit->creationDate ||
            operationTime.date - deposit->creationDate < deposit->termDays) {
            printRefusal(operationTime, "Client error. Deposit not yet matured");
            return false;
        }
        const TransferResult result = withdrawCash(*account, amount, operationTime);
        if (result == TransferResult::InsufficientFunds) {
            printRefusal(operationTime, "Client error. Insufficient funds");
            return false;
        }
        if (result != TransferResult::Success) {
            throw std::runtime_error("Не удалось снять средства вклада, код: " + std::to_string(static_cast<int>(result)));
        }
        // После снятия всех средств вклад закрывается автоматически.
        if (account->balance == 0.0) account->closed = true;
        std::printf("%llu # %llu:%llu # Funds Withdrawn %llu # ",
            operationTime.date, operationTime.time.hour, operationTime.time.minute, accountId);
        printMoney(account->balance);
        std::printf("\n");
        return true;
    }
    if (account->origin != AccountOrigin::CurrentAccount &&
        account->origin != AccountOrigin::DebitCard &&
        account->origin != AccountOrigin::CreditCard) {
        throw std::runtime_error("Снятие со счета с данным происхождением пока не поддерживается");
    }

    // поиск лицевого счета банка по валюте
    Account* bankAccount = findBankAccountByCurrency(bank, account->currency);
    if (bankAccount == nullptr) throw std::runtime_error("Не найден лицевой счет банка для тарифа");

    // тариф 0.25% но не менее 2.5
    const Money fee = std::max(2.5, roundInterest(amount * 0.0025));

    // хватает ли денег одновременно на снятие и тариф? если да то выполняет оба действия
    /*
    1 cчет клиента -> наличные клиенту
    2 cчет клиента -> лицевой счет банка (тариф)
    */
    const TransferResult result = withdrawCashWithFee(*account, *bankAccount, amount, fee, operationTime);
    if (result == TransferResult::InsufficientFunds) {
        /*
        баланс клиента: 101.000
        снять: 100.000
        тариф: 2.500 (100 * 0.025)
        всего необходимо: 102.500
        */
        printRefusal(operationTime, "Client error. Insufficient funds");
        return false;
    }
    if (result != TransferResult::Success) {
        throw std::runtime_error("Не удалось снять средства, код: " + std::to_string(static_cast<int>(result)));
    }

    std::printf("%llu # %llu:%llu # Funds Withdrawn %llu # ",
        operationTime.date, operationTime.time.hour, operationTime.time.minute, 
        accountId);
    
    printMoney(account->balance);
    std::printf("\n");
    // 1 # 10:5 # Funds Withdrawn 101 # 397.500

    return true;
}
