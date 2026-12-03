#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

#include <bank/BankLookup.hpp>
#include <bank/CurrencyExchange.hpp>
#include <bank/Interest.hpp>
#include <bank/Transfer.hpp>
#include <types/Money.hpp>

namespace {
void trimTrailingSpaces(char* text) {
    std::size_t length = std::strlen(text);
    while (length > 0 && text[length - 1] == ' ') {
        text[--length] = '\0';
    }
}
} // namespace

bool exchangeCurrency(BankState& bank, const char* operation, DateTime operationTime) {
    // Currency Exchange # продаваемая валюта -> покупаемая валюта # сумма
    // пример: Currency Exchange # RUB -> USD # 10000.000
    char soldText[100]{};
    char boughtText[100]{};
    unsigned long long whole = 0;
    unsigned long long thousandths = 0;
    int endOffset = 0;
    const int fields = std::sscanf(operation,
        " Currency Exchange # %99[a-zA-Z0-9/_ ] -> %99[a-zA-Z0-9/_ ] # %llu.%llu %n",
        soldText, 
        boughtText, 
        &whole, &thousandths, &endOffset);
    if (fields != 4 || endOffset == 0 || operation[endOffset] != '\0') {
        throw std::runtime_error(std::string("Некорректная операция Currency Exchange: ") + operation);
    }
    
    trimTrailingSpaces(soldText);
    trimTrailingSpaces(boughtText);
    
    const Currency sold = parseCurrency(soldText);
    const Currency bought = parseCurrency(boughtText);
    const Money soldAmount = moneyFromParts(whole, thousandths);
    if (soldAmount <= 0.0 || sold == bought) {
        throw std::runtime_error("Для обмена нужны положительная сумма и разные валюты");
    }

    // поиск курса валюты - перебор таблицы курсов
    const ExchangeRate* rate = nullptr;
    for (std::size_t i = 0; i < bank.exchangeRates.size(); ++i) {
        const ExchangeRate* candidate = bank.exchangeRates.get(i);
        if (candidate->soldCurrency == sold && candidate->boughtCurrency == bought) {
            if (rate != nullptr) {
                throw std::runtime_error("Найдено несколько курсов для обмена");
            }
            rate = candidate;
        }
    }
    if (rate == nullptr) throw std::runtime_error("Не найден курс для обмена валют");

    // расчет покупаемой суммы (продаваемая * rate)
    const Money boughtAmount = roundInterest(soldAmount * rate->rate);
    if (boughtAmount <= 0.0) throw std::runtime_error("Сумма обмена после округления равна нулю");

    // поиск лицевых счетов банка для обоих валют
    Account* soldAccount = findBankAccountByCurrency(bank, sold);
    Account* boughtAccount = findBankAccountByCurrency(bank, bought);
    if (soldAccount == nullptr || boughtAccount == nullptr) {
        throw std::runtime_error("Не найден лицевой счет банка для обмена валют");
    }

    const TransferResult result = exchangeCash(*soldAccount, *boughtAccount,
        soldAmount, boughtAmount, operationTime);
    if (result == TransferResult::InsufficientFunds) {
        std::printf("%llu # %llu:%llu # Can't perform exchange\n",
            operationTime.date, operationTime.time.hour, operationTime.time.minute);
        
            return false;
    }
    if (result != TransferResult::Success) {
        throw std::runtime_error("Не удалось обменять валюту, код: " + std::to_string(static_cast<int>(result)));
    }

    std::printf("%llu # %llu:%llu # Currency Exchange Performed # ",
        operationTime.date, operationTime.time.hour, operationTime.time.minute);
    printMoney(boughtAmount);
    std::printf("\n");

    return true;
}
