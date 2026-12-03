#include <cstdio>

#include <bank/BalanceInquiry.hpp>
#include <types/Money.hpp>

BalanceInquiryResult inquireBalance(const BankState& bank, 
    unsigned long long clientId,
    unsigned long long accountId) 
{
    const Account* account = bank.accounts.findById(accountId);
    if (account == nullptr) {
        return {BalanceInquiryStatus::UnknownAccount, 0.0};
    }

    // обход таблицы клиентских счетов
    for (std::size_t i = 0; i < bank.clientAccounts.size(); ++i) {
        const ClientAccount* clientAccount = bank.clientAccounts.get(i);
        if (clientAccount->clientId == clientId && clientAccount->accountId == accountId) {
            if (account->closed) return {BalanceInquiryStatus::AccountClosed, 0.0};
            return {
                BalanceInquiryStatus::Success, 
                account->balance
            };
        }
    }

    // обход таблицы клинетских кредитов
    for (std::size_t i = 0; i < bank.clientCredits.size(); ++i) {
        const ClientCredit* clientCredit = bank.clientCredits.get(i);
        if (clientCredit->clientId == clientId && clientCredit->accountId == accountId) {
            if (account->closed) return {BalanceInquiryStatus::AccountClosed, 0.0};
            return {
                BalanceInquiryStatus::Success, 
                account->balance
            };
        }
    }

    return {BalanceInquiryStatus::AccessDenied, 0.0};
}

/*
пример вывода:
    5 # 10:0 # Balance of 101 # 1500.005
*/
void printBalanceInquiry(DateTime timestamp, unsigned long long accountId, Money balance) {
    const MoneyParts parts = moneyToParts(balance);
    std::printf("%llu # %llu:%llu # Balance of %llu # %s%llu.%03llu\n", 
        timestamp.date, timestamp.time.hour, timestamp.time.minute, 
        accountId,
        parts.negative ? "-" : "", parts.whole, parts.thousandths);
}
