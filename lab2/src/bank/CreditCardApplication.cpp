#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

#include <bank/CreditCardApplication.hpp>
#include <types/Money.hpp>

namespace {
void trimTrailingSpaces(char* text) {
    std::size_t length = std::strlen(text);
    while (length > 0 && text[length - 1] == ' ') {
        text[--length] = '\0';
    }
}
} // namespace

void requestCreditCard(BankState& bank,
    unsigned long long clientId,
    const char* operation,
    DateTime operationTime)
{
    char currencyText[100]{};
    char creditTypeText[100]{};
    unsigned long long whole = 0;
    unsigned long long thousandths = 0;
    int endOffset = 0;

    // Формат операции: "Request Credit Card # валюта # тип кредита # сумма"
    const int fields = std::sscanf(
        operation, " Request Credit Card # %99[a-zA-Z0-9/_ -] # %99[a-zA-Z0-9/_ -] # %llu.%llu %n",
        currencyText, creditTypeText, &whole, &thousandths, &endOffset
    );
    if (fields != 4 || endOffset == 0 || operation[endOffset] != '\0') {
        throw std::runtime_error(std::string("Некорректная операция Request Credit Card: ") + operation);
    }

    trimTrailingSpaces(currencyText);
    trimTrailingSpaces(creditTypeText);

    CreditCardApplication application{
        clientId,
        parseCurrency(currencyText),
        parseCreditType(creditTypeText),
        moneyFromParts(whole, thousandths),
        operationTime
    };
    if (!bank.creditCardApplications.add(application)) {
        throw std::runtime_error("Таблица заявок на кредитные карты заполнена");
    }

    std::printf("%llu # %llu:%llu # Credit Card Application Received\n",
        operationTime.date, operationTime.time.hour, operationTime.time.minute);
}
