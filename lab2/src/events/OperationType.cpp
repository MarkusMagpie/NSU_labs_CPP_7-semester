#include <cctype>
#include <cstring>
#include <stdexcept>
#include <string>

#include <events/OperationType.hpp>

OperationType parseOperationType(const char* operation) {
    const char* separator = std::strchr(operation, '#');
    if (separator == nullptr) {
        throw std::runtime_error(std::string("Нераспознанная операция: ") + operation);
    }

    // выделить название до '#' не захватывая окружающие пробелы
    const char* begin = operation;
    while (begin < separator && std::isspace(static_cast<unsigned char>(*begin))) {
        ++begin;
    }
    const char* end = separator;
    while (end > begin && std::isspace(static_cast<unsigned char>(*(end - 1)))) {
        --end;
    }
    const std::size_t length = static_cast<std::size_t>(end - begin);
    char name[100]{};
    if (length >= sizeof(name)) {
        throw std::runtime_error(std::string("Нераспознанная операция: ") + operation);
    }
    std::memcpy(name, begin, length);

    if (std::strncmp(name, "Balance Inquiry", 100) == 0) return OperationType::BalanceInquiry;
    if (std::strncmp(name, "Create Account", 100) == 0) return OperationType::CreateAccount;
    if (std::strncmp(name, "Close Account", 100) == 0) return OperationType::CloseAccount;
    if (std::strncmp(name, "Withdraw Funds", 100) == 0) return OperationType::WithdrawFunds;
    if (std::strncmp(name, "Top-up Founds", 100) == 0) return OperationType::TopUpFunds;
    if (std::strncmp(name, "Get Loan", 100) == 0) return OperationType::GetLoan;
    if (std::strncmp(name, "Request Credit Card", 100) == 0) return OperationType::RequestCreditCard;
    if (std::strncmp(name, "Get Credit Card", 100) == 0) return OperationType::GetCreditCard;
    if (std::strncmp(name, "Make Deposit", 100) == 0) return OperationType::MakeDeposit;
    if (std::strncmp(name, "Request Debit Card", 100) == 0) return OperationType::RequestDebitCard;
    if (std::strncmp(name, "Get Debit Card", 100) == 0) return OperationType::GetDebitCard;
    if (std::strncmp(name, "Currency Exchange", 100) == 0) return OperationType::CurrencyExchange;

    throw std::runtime_error(std::string("Нераспознанная операция: ") + operation);
}

unsigned long long operationDurationMinutes(OperationType type) {
    switch (type) {
        case OperationType::BalanceInquiry: return 5;
        case OperationType::CreateAccount: return 10;
        case OperationType::CloseAccount: return 25;
        case OperationType::GetLoan: return 45;
        case OperationType::MakeDeposit: return 20;
        case OperationType::CurrencyExchange: return 10;
        case OperationType::TopUpFunds: return 5;
        case OperationType::WithdrawFunds: return 5; // в ТЗ указаны и 5 и 10 минут
        case OperationType::RequestDebitCard: return 10;
        case OperationType::GetDebitCard: return 5;
        case OperationType::RequestCreditCard: return 10;
        case OperationType::GetCreditCard: return 5;
        
        default: throw std::runtime_error("Длительность операции пока не реализована");
    }
}
