#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>

#include <bank/BankLookup.hpp>
#include <bank/BankTariffs.hpp>
#include <bank/CreditCardApplication.hpp>
#include <bank/Transfer.hpp>
#include <types/DateTime.hpp>
#include <types/Money.hpp>

namespace {
// убрать пробелы справа
void trimTrailingSpaces(char* text) {
    std::size_t length = std::strlen(text);
    while (length > 0 && text[length - 1] == ' ') {
        text[--length] = '\0';
    }
}

// получить номер столбца таблиц для типа клиента
std::size_t clientTypeIndex(ClientType type) {
    switch (type) {
        case ClientType::IndividualClient: return 0;
        case ClientType::VipIndividualClient: return 1;
        case ClientType::LegalEntity: return 2;
        case ClientType::VipLegalEntity: return 3;
        case ClientType::NotAClient: break;
    }
    throw std::invalid_argument("Нельзя выдать кредитную карту данному типу клиента");
}

// получить номер строки таблиц для валюты
std::size_t currencyIndex(Currency currency) {
    switch (currency) {
        case Currency::RUB: return 0;
        case Currency::YUAN: return 1;
        case Currency::USD: return 2;
        case Currency::EUR: return 3;
    }
    throw std::invalid_argument("Неизвестная валюта кредитной карты");
}

// выбрать свободный положительный номер
template <typename TableType>
unsigned long long nextAvailableId(const TableType& table) {
    const std::size_t maxCandidate = table.size() + 1;
    auto used = std::make_unique<bool[]>(maxCandidate + 1);

    for (std::size_t i = 0; i < table.size(); ++i) {
        const unsigned long long id = table.get(i)->id;
        if (id > 0 && id <= maxCandidate) {
            used[static_cast<std::size_t>(id)] = true;
        }
    }
    for (std::size_t id = 1; id <= maxCandidate; ++id) {
        if (!used[id]) return static_cast<unsigned long long>(id);
    }
    throw std::logic_error("Не удалось выбрать свободный номер");
}

// подсчитать счета клиента в заданной валюте
std::size_t countClientAccounts(const BankState& bank, unsigned long long clientId, Currency currency) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < bank.clientAccounts.size(); ++i) {
        const ClientAccount* link = bank.clientAccounts.get(i);
        if (link->clientId != clientId) continue;
        const Account* account = bank.accounts.findById(link->accountId);
        if (account == nullptr) throw std::runtime_error("Не найден связанный счет клиента");
        if (!account->closed && account->currency == currency) ++count;
    }
    for (std::size_t i = 0; i < bank.clientCredits.size(); ++i) {
        const ClientCredit* link = bank.clientCredits.get(i);
        if (link->clientId != clientId) continue;
        const Account* account = bank.accounts.findById(link->accountId);
        if (account == nullptr) throw std::runtime_error("Не найден связанный кредитный счет клиента");
        if (!account->closed && account->currency == currency) ++count;
    }
    return count;
}

void printRefusal(DateTime time, const char* message) {
    std::printf("%llu # %llu:%llu # %s\n", time.date, time.time.hour, time.time.minute, message);
}
} // namespace



bool getCreditCard(BankState& bank,
    unsigned long long clientId,
    const char* operation,
    DateTime arrivalTime,
    DateTime operationTime)
{
    /* --- разбор строки операции --- */
    char currencyText[100]{};
    char creditTypeText[100]{};
    unsigned long long whole = 0;
    unsigned long long thousandths = 0;
    int endOffset = 0;
    // Get Credit Card # валюта # тип кредита # сумма
    // пример: Get Credit Card # RUB # Charged Daily # 100000.000
    int fields = std::sscanf(
        operation, " Get Credit Card # %99[a-zA-Z0-9/_ -] # %99[a-zA-Z0-9/_ -] # %llu.%llu %n",
        currencyText, creditTypeText, &whole, &thousandths, &endOffset
    );
    if (fields != 4 || endOffset == 0 || operation[endOffset] != '\0') {
        throw std::runtime_error(std::string("Некорректная операция Get Credit Card: ") + operation);
    }
    trimTrailingSpaces(currencyText);
    trimTrailingSpaces(creditTypeText);
    /* ------------------------------ */

    Currency currency = parseCurrency(currencyText);
    CreditType creditType = parseCreditType(creditTypeText);
    Money amount = moneyFromParts(whole, thousandths); // сумма кредита
    if (amount <= 0.0) throw std::runtime_error("Сумма кредитной карты должна быть положительной");

    Client* client = bank.clients.findById(clientId);
    if (client == nullptr) throw std::runtime_error("Клиент для выдачи кредитной карты не найден");

    // индексы для таблиц и вид ставки
    std::size_t clientIndex = clientTypeIndex(client->type);
    std::size_t currencyRow = currencyIndex(currency);

    // последняя неиспользованная заявка с теми же параметрами
    CreditCardApplication* selected = nullptr;
    for (std::size_t i = 0; i < bank.creditCardApplications.size(); ++i) {
        CreditCardApplication* application = bank.creditCardApplications.get(i);
        if (application->issued || 
            application->clientId != clientId ||
            application->currency != currency || 
            application->creditType != creditType ||
            application->creditAmount != amount ||
            compareDateTime(application->submittedAt, arrivalTime) > 0) // заявка была подана после обращения за картой
        {
            continue;
        }
        if (selected == nullptr || compareDateTime(application->submittedAt, selected->submittedAt) > 0) {
            selected = application;
        }
    }
    if (selected == nullptr) throw std::runtime_error("Не найдена подходящая заявка на кредитную карту");

    // срок В ДНЯХ считается по дате обращения за картой (arrivalTime.date) - как при получении дебетовой
    const Date daysSinceApplication = arrivalTime.date - selected->submittedAt.date;
    if (daysSinceApplication < 3) {
        printRefusal(operationTime, "Client error. Credit Card application not yet approved");
        return false;
    }
    if (daysSinceApplication > 30) {
        printRefusal(operationTime, "Client error. Credit Card application out of date");
        return false;
    }

    /*
    В случае превышения количества счетов в операциях “Открытие счета”, “Получение займа”, “Получение
        кредитной карты”, “Открытие вклада”, “Получение дебетовой карты” требуется отказать клиенту с
        формулировкой “Ошибка клиента” (Client error. Active account limit reached).
    */
    if (countClientAccounts(bank, clientId, currency) >= BankTariffs::accountLimits[currencyRow][clientIndex]) {
        printRefusal(operationTime, "Client error. Active account limit reached");
        return false;
    }

    // превышение лимита суммы карты
    if (amount > BankTariffs::creditLimits[currencyRow][clientIndex]) {
        printRefusal(operationTime, "Can't process credit card");
        return false;
    }

    // проверка вместимости 3 таблиц (счет, вклад, счет кредита) в которые будут сделаны новые записи
    if (bank.accounts.size() >= AccountTable::capacity ||
        bank.credits.size() >= CreditTable::capacity ||
        bank.clientCredits.size() >= ClientCreditTable::capacity) {
        throw std::runtime_error("Недостаточно места для открытия счета кредитной карты");
    }

    Account* bankAccount = findBankAccountByCurrency(bank, currency);
    if (bankAccount == nullptr) throw std::runtime_error("Не найден лицевой счет банка для кредитной карты");
    if (bankAccount->balance < amount) {
        printRefusal(operationTime, "Can't process credit card");
        return false;
    }

    const unsigned long long accountId = nextAvailableId(bank.accounts);
    const unsigned long long creditId = nextAvailableId(bank.credits);
    Account account{accountId, AccountType::Credit, 0.0, currency};
    account.origin = AccountOrigin::CreditCard;
    account.dailyMinBalance = account.balance;
    Credit credit{creditId, BankTariffs::creditCardRates[currencyRow][clientIndex], amount, creditType};
    ClientCredit clientCredit{clientId, accountId, creditId};

    // 1 - выдача полной суммы кредита со счета банка на новый счет
    const TransferResult issueResult = transfer(*bankAccount, account, amount, operationTime);
    if (issueResult != TransferResult::Success) {
        throw std::runtime_error("Не удалось перевести сумму кредитной карты, код: " +
            std::to_string(static_cast<int>(issueResult)));
    }

    // 2 - тариф открытия удерживается со счета карты
    const TransferResult feeResult = transfer(account, *bankAccount, BankTariffs::openingFees[currencyRow][clientIndex],
        operationTime, OverdraftPolicy::Allow);
    if (feeResult != TransferResult::Success) {
        throw std::runtime_error("Не удалось перевести тариф открытия кредитной карты, код: " +
            std::to_string(static_cast<int>(feeResult)));
    }

    // вместимость проверена до переводов; таблицы не изменяются параллельно
    if (!bank.accounts.add(account) || 
        !bank.credits.add(credit) || 
        !bank.clientCredits.add(clientCredit)) {
        throw std::logic_error("Не удалось сохранить счет кредитной карты");
    }

    selected->issued = true;

    // пример вывода подтверждения операции: "4 # 10:5 # Credit Card Approved # 102 # 90000.000"
    std::printf("%llu # %llu:%llu # Credit Card Approved # %llu # ",
        operationTime.date, operationTime.time.hour, operationTime.time.minute, 
        accountId);
    
    printMoney(account.balance);
    std::printf("\n");

    return true;
}
