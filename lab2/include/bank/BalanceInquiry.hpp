#pragma once

#include <bank/BankState.hpp>

/* исходы операции "узнать баланс счета" */
enum class BalanceInquiryStatus {
    Success,
    UnknownAccount,
    AccessDenied,
    AccountClosed
};

struct BalanceInquiryResult {
    BalanceInquiryStatus status;
    Money balance; // только при Success
};

// проверка баланса счета accountId для уже установленного клиента банка
BalanceInquiryResult inquireBalance(const BankState& bank, unsigned long long clientId, unsigned long long accountId);
// вывод информации об операции в формате “%llu # %llu:%llu # Balance of %llu # %llu.%llu”
void printBalanceInquiry(DateTime timestamp, unsigned long long accountId, Money balance);
