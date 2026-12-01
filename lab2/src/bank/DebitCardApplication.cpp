#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

#include <bank/DebitCardApplication.hpp>

namespace {
void trimTrailingSpaces(char* text) {
    std::size_t length = std::strlen(text);
    while (length > 0 && text[length - 1] == ' ') {
        text[--length] = '\0';
    }
}
} // namespace

void requestDebitCard(BankState& bank, 
    unsigned long long clientId,
    const char* operation, 
    DateTime operationTime) 
{
    char currencyText[100]{};
    char depositTypeText[100]{};
    int endOffset = 0;

    // Формат операции: “Request Debit Card # %99[a-zA-Z0-9/_ ] # %99[a-zA-Z0-9/_ ]” - валюта, тип вклада
    const int fields = std::sscanf(
        operation, " Request Debit Card # %99[a-zA-Z0-9/_ -] # %99[a-zA-Z0-9/_ -] %n",
        currencyText, depositTypeText, &endOffset
    );
    if (fields != 2 || endOffset == 0 || operation[endOffset] != '\0') {
        throw std::runtime_error(std::string("Некорректная операция Request Debit Card: ") + operation);
    }
    
    trimTrailingSpaces(currencyText);
    trimTrailingSpaces(depositTypeText);

    DebitCardApplication application{
        clientId,
        parseCurrency(currencyText),
        parseDepositType(depositTypeText),
        operationTime
    };

    if (!bank.debitCardApplications.add(application)) {
        throw std::runtime_error("Таблица заявок на дебетовые карты заполнена");
    }

    std::printf("%llu # %llu:%llu # Debit Card Application Received\n",
        operationTime.date, operationTime.time.hour, operationTime.time.minute);
}
