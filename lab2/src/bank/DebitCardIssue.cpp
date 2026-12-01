#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>

#include <bank/BankLookup.hpp>
#include <bank/DebitCardApplication.hpp>
#include <bank/Transfer.hpp>
#include <types/DateTime.hpp>

namespace {
// убрать пробелы справа
void trimTrailingSpaces(char* text) {
    std::size_t length = std::strlen(text);

    while (length > 0 && text[length - 1] == ' ') {
        text[--length] = '\0';
    }
}

// получить номер столбца таблицы тарифов для типа клиента
std::size_t clientTypeIndex(ClientType type) {
    switch (type) {
        case ClientType::IndividualClient: return 0;
        case ClientType::VipIndividualClient: return 1;
        case ClientType::LegalEntity: return 2;
        case ClientType::VipLegalEntity: return 3;
        case ClientType::NotAClient: break;
    }

    throw std::invalid_argument("Нельзя выдать дебетовую карту данному типу клиента");
}

// получить номер строки таблицы тарифов для валюты
std::size_t currencyIndex(Currency currency) {
    switch (currency) {
        case Currency::RUB: return 0;
        case Currency::YUAN: return 1;
        case Currency::USD: return 2;
        case Currency::EUR: return 3;
    }

    throw std::invalid_argument("Неизвестная валюта дебетовой карты");
}

// выбрать вид ставки
bool usesMinimum(DepositType type) {
    switch (type) {
        // ставка на остаток
        case DepositType::DailyRemaining:
        case DepositType::MonthlyRemaining:
        case DepositType::QuarterlyRemaining:
        case DepositType::SemiAnnuallyRemaining:
        case DepositType::AnnuallyRemaining:
            return false;
        // ставка на минимум
        case DepositType::DailyMin:
        case DepositType::MonthlyMin:
        case DepositType::QuarterlyMin:
        case DepositType::SemiAnnuallyMin:
        case DepositType::AnnuallyMin:
            return true;
    }

    throw std::invalid_argument("Неизвестный тип вклада дебетовой карты");
}

// выбрать свободный положительный номер
template <typename TableType>
unsigned long long nextAvailableId(const TableType& table) {
    const std::size_t maxCandidate = table.size() + 1;
    // массив флагов
    auto used = std::make_unique<bool[]>(maxCandidate + 1);
    
    // его заполнение
    for (std::size_t i = 0; i < table.size(); ++i) {
        const unsigned long long id = table.get(i)->id;
        if (id > 0 && id <= maxCandidate) {
            used[static_cast<std::size_t>(id)] = true;
        }
    }

    // поиск первого свободного номера
    for (std::size_t id = 1; id <= maxCandidate; ++id) {
        if (!used[id]) {
            return static_cast<unsigned long long>(id);
        }
    }

    throw std::logic_error("Не удалось выбрать свободный номер");
}

// подсчитать счета клиента clientId в валюте currency
std::size_t countClientAccounts(const BankState& bank, unsigned long long clientId, Currency currency) {
    std::size_t count = 0;
    // просмотр bank.clientAccounts связи клиента со счетами вкладов
    for (std::size_t i = 0; i < bank.clientAccounts.size(); ++i) {
        const ClientAccount* link = bank.clientAccounts.get(i);
        if (link->clientId != clientId) continue;
        const Account* account = bank.accounts.findById(link->accountId);

        if (account == nullptr) throw std::runtime_error("Не найден связанный счет клиента");
        
        if (account->currency == currency) ++count;
    }

    // просмотр bank.clientCredits связи клиента с кредитными счетами
    for (std::size_t i = 0; i < bank.clientCredits.size(); ++i) {
        const ClientCredit* link = bank.clientCredits.get(i);
        if (link->clientId != clientId) continue;
        const Account* account = bank.accounts.findById(link->accountId);
        
        if (account == nullptr) throw std::runtime_error("Не найден связанный кредитный счет клиента");
        
        if (account->currency == currency) ++count;
    }

    return count;
}

/* например: "6 # 11:5 # Client error. Debit Card application not yet approved" */
void printRefusal(DateTime time, const char* message) {
    std::printf("%llu # %llu:%llu # %s\n", 
        time.date, time.time.hour, time.time.minute, 
        message);
}
} // namespace



bool getDebitCard(BankState& bank, 
    unsigned long long clientId, 
    const char* operation,
    DateTime arrivalTime, 
    DateTime operationTime) 
{
    /* --- разбор строки операции --- */
    char currencyText[100]{};
    char depositTypeText[100]{};
    int endOffset = 0;
    // Формат операции: “Get Debit Card # %99[a-zA-Z0-9/_ ] # %99[a-zA-Z0-9/_ ]”
    // пример: "Get Debit Card # RUB # Compounded Daily Remaining"
    const int fields = std::sscanf(
        operation, " Get Debit Card # %99[a-zA-Z0-9/_ -] # %99[a-zA-Z0-9/_ -] %n",
        currencyText, depositTypeText, &endOffset
    );
    if (fields != 2 || endOffset == 0 || operation[endOffset] != '\0') {
        throw std::runtime_error(std::string("Некорректная операция Get Debit Card: ") + operation);
    }
    trimTrailingSpaces(currencyText);
    trimTrailingSpaces(depositTypeText);
    /* ------------------------------ */

    const Currency currency = parseCurrency(currencyText);
    const DepositType depositType = parseDepositType(depositTypeText);

    const Client* client = bank.clients.findById(clientId);
    if (client == nullptr) throw std::runtime_error("Клиент для выдачи ему дебетовой карты не найден");

    // индексы для таблиц и вид ставки
    const std::size_t clientIndex = clientTypeIndex(client->type);
    const std::size_t currencyRow = currencyIndex(currency);
    const bool minimum = usesMinimum(depositType);

    // выбор последней неиспользованной заявки на дебетовую карту с теми же параметрами
    DebitCardApplication* selected = nullptr;
    for (std::size_t i = 0; i < bank.debitCardApplications.size(); ++i) {
        DebitCardApplication* application = bank.debitCardApplications.get(i);
        if (application->issued || // по заявке уже выдали карту
            application->clientId != clientId || // заявка принадлежит другому клиенту
            application->currency != currency || 
            application->depositType != depositType ||
            compareDateTime(application->submittedAt, arrivalTime) > 0) // заявка была подана позже, чем посетитель обратился за картой
        {
            continue;
        }
        if (selected == nullptr || 
            compareDateTime(application->submittedAt, selected->submittedAt) > 0) {
            selected = application;
        }
    }
    if (selected == nullptr) {
        throw std::runtime_error("Не найдена подходящая заявка на дебетовую карту");
    }

    /* --- Проверка срока заявки ---*/
    const Date daysSinceApplication = arrivalTime.date - selected->submittedAt.date;
    if (daysSinceApplication < 5) {
        printRefusal(operationTime, "Client error. Debit Card application not yet approved");
        return false;
    }
    if (daysSinceApplication > 15) {
        printRefusal(operationTime, "Client error. Debit Card application out of date");
        return false;
    }
    /* -----------------------------*/

    // строки: RUB, YUAN, USD, EUR; столбцы: обычный/VIP клиент, физлицо/юрлицо
    /*
    Максимальное количество счетов, которые может иметь открытыми клиент банка, включая счета займов,
        счета кредитных карт, счета дебетовых карт, счета вкладов и обычные счета
    */
    static constexpr unsigned long long accountLimits[4][4] = {
        {3, 5, 10, 25}, 
        {1, 5, 5, 15}, 
        {1, 3, 5, 10}, 
        {1, 3, 5, 10}
    };
    // тарифы из операции "открытие счета"
    static constexpr Money openingFees[4][4] = {
        {10000, 4000, 25000, 15000}, 
        {2000, 1000, 5000, 2000},
        {100, 50, 200, 100}, 
        {100, 50, 200, 100}
    };
    static constexpr double remainingRates[4][4] = {
        {3.9, 5.3, 4.2, 6.2}, 
        {2.1, 2.5, 3.2, 4.9},
        {0.7, 1.0, 1.7, 2.1}, 
        {0.74, 0.9, 1.4, 1.95}
    };
    static constexpr double minimumRates[4][4] = {
        {4.5, 5.7, 5.1, 6.7}, 
        {2.4, 3.1, 3.7, 5.1},
        {0.9, 1.2, 1.9, 2.3}, 
        {0.83, 1.15, 1.6, 2.3}
    };

    /*
    В случае превышения количества счетов в операциях “Открытие счета”, “Получение займа”, “Получение
        кредитной карты”, “Открытие вклада”, “Получение дебетовой карты” требуется отказать клиенту с
        формулировкой “Ошибка клиента” (Client error. Active account limit reached).
    */
    if (countClientAccounts(bank, clientId, currency) >= accountLimits[currencyRow][clientIndex]) {
        printRefusal(operationTime, "Client error. Active account limit reached");
        return false;
    }
    // проверка вместимости 3 таблиц (счет, вклад, счет клиента) в которые будут сделаны новые записи
    if (bank.accounts.size() >= AccountTable::capacity ||
        bank.deposits.size() >= DepositTable::capacity ||
        bank.clientAccounts.size() >= ClientAccountTable::capacity) {
        throw std::runtime_error("Недостаточно места для открытия счёта дебетовой карты");
    }

    // поиск счета банка - на него будет зачислен тариф
    Account* bankAccount = findBankAccountByCurrency(bank, currency);
    if (bankAccount == nullptr) throw std::runtime_error("Не найден лицевой счёт банка для тарифа");

    // свободные номера для нового счета и вклада
    const unsigned long long accountId = nextAvailableId(bank.accounts);
    const unsigned long long depositId = nextAvailableId(bank.deposits);

    /* --- подготовка 3 записей --- */
    // 1 - счет карты (начальный)
    Account account{accountId, AccountType::Debit, 0.0, currency};
    account.dailyMinBalance = account.balance;
    // 2 - вклад
    Deposit deposit{depositId,
        minimum ? minimumRates[currencyRow][clientIndex] : remainingRates[currencyRow][clientIndex],
        depositType, 
        operationTime.date, 
        0};
    // 3 - счет клиента - связь клиента с созданным счетом и вкладом
    ClientAccount clientAccount{clientId, accountId, depositId};

    // списание тарифа с начального нулевого счета карты на лицевой счет банка
    const TransferResult result = transfer(account, *bankAccount, 
        openingFees[currencyRow][clientIndex],
        operationTime, 
        OverdraftPolicy::Allow);
    if (result != TransferResult::Success) {
        throw std::runtime_error("Не удалось перевести тариф открытия дебетовой карты, возвращенный код: " +
            std::to_string(static_cast<int>(result)));
    }

    // Вместимость проверена до перевода; таблицы не изменяются параллельно.
    if (!bank.accounts.add(account) || !bank.deposits.add(deposit) || !bank.clientAccounts.add(clientAccount)) {
        throw std::logic_error("Не удалось сохранить счёт дебетовой карты");
    }

    selected->issued = true;
    
    std::printf("%llu # %llu:%llu # Debit Card Approved # %llu\n",
        operationTime.date, operationTime.time.hour, operationTime.time.minute, 
        accountId);
    
    return true;
}
