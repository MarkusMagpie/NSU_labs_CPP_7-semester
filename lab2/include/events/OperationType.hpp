#pragma once

// все виды услуг/операций при событии PersonalAppeal (личном обращении клиента)
enum class OperationType {
    BalanceInquiry,
    CreateAccount,
    CloseAccount,
    WithdrawFunds,
    TopUpFunds,
    GetLoan,
    RequestCreditCard,
    GetCreditCard,
    MakeDeposit,
    RequestDebitCard,
    GetDebitCard,
    CurrencyExchange
};

// определить тип по названию до '#'
OperationType parseOperationType(const char* operation);
// длительность услуг в минутах
unsigned long long operationDurationMinutes(OperationType type);
