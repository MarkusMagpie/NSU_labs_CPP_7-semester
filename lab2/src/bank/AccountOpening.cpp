#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>

#include <bank/AccountOpening.hpp>
#include <bank/BankLookup.hpp>
#include <bank/BankTariffs.hpp>
#include <bank/Transfer.hpp>
#include <types/Money.hpp>

namespace {
// получить номер столбца таблиц для типа клиента
std::size_t clientTypeIndex(ClientType type) {
    switch (type) {
        case ClientType::IndividualClient: return 0;
        case ClientType::VipIndividualClient: return 1;
        case ClientType::LegalEntity: return 2;
        case ClientType::VipLegalEntity: return 3;
        case ClientType::NotAClient: break;
    }

    throw std::invalid_argument("Нельзя открыть счет данному типу клиента");
}

// получить номер строки таблиц для валюты
std::size_t currencyIndex(Currency currency) {
    switch (currency) {
        case Currency::RUB: return 0;
        case Currency::YUAN: return 1;
        case Currency::USD: return 2;
        case Currency::EUR: return 3;
    }

    throw std::invalid_argument("Неизвестная валюта счета");
}

// выбрать свободный положительный номер в table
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
} // namespace



bool createAccount(BankState& bank, // состояние банка
    unsigned long long clientId, // номер клиента которому открывается счет
    const char* operation, // строка операции; например "Create Account # RUB"
    DateTime operationTime) // время завершения услуги
{
    /* --- разбор строки "Create Account # валюта" --- */
    char currencyText[100]{};
    int endOffset = 0;
    const int fields = std::sscanf(operation, " Create Account # %99[a-zA-Z0-9/_ ] %n",
        currencyText, &endOffset);
    if (fields != 1 || endOffset == 0 || operation[endOffset] != '\0') {
        throw std::runtime_error(std::string("Некорректная операция Create Account: ") + operation);
    }

    std::size_t length = std::strlen(currencyText);
    while (length > 0 && currencyText[length - 1] == ' ') {
        currencyText[--length] = '\0';
    }
    const Currency currency = parseCurrency(currencyText);
    /* ----------------------------------------------- */

    const Client* client = bank.clients.findById(clientId);
    if (client == nullptr) throw std::runtime_error("Клиент для открытия счета не найден");

    // столбец клиента
    const std::size_t clientIndex = clientTypeIndex(client->type);
    // строка валюты
    const std::size_t currencyRow = currencyIndex(currency);

    // проверка лимита счетов
    if (countClientAccounts(bank, clientId, currency) >= BankTariffs::accountLimits[currencyRow][clientIndex]) {
        std::printf("%llu # %llu:%llu # Client error. Active account limit reached\n",
            operationTime.date, operationTime.time.hour, operationTime.time.minute);
        return false;
    }

    // проверка вместимости 3 таблиц (счет, вклад, счетов клиента) в которые будут сделаны новые записи
    if (bank.accounts.size() >= AccountTable::capacity ||
        bank.deposits.size() >= DepositTable::capacity ||
        bank.clientAccounts.size() >= ClientAccountTable::capacity) {
        throw std::runtime_error("Недостаточно места для открытия счета");
    }

    // лицевой счет банка с нужной валютой
    Account* bankAccount = findBankAccountByCurrency(bank, currency);
    if (bankAccount == nullptr) {
        throw std::runtime_error("Не найден лицевой счет банка для тарифа");
    }

    // выбор свободных номеров для записи и подготовка новых записей в таблицы
    const unsigned long long accountId = nextAvailableId(bank.accounts);
    const unsigned long long depositId = nextAvailableId(bank.deposits);
    Account account{accountId, AccountType::Deposit, 0.0, currency};
    account.origin = AccountOrigin::CurrentAccount; // происхождение счета для операции "Пополнение счёта"
    account.dailyMinBalance = account.balance;
    Deposit deposit{depositId, 0.0, DepositType::DailyRemaining, operationTime.date, 0};
    ClientAccount clientAccount{clientId, accountId, depositId};

    // оплата тарифа открытия счета: новый счет клиента -> лицевой счет банка
    const TransferResult result = transfer(account, *bankAccount,
        BankTariffs::openingFees[currencyRow][clientIndex], 
        operationTime, 
        OverdraftPolicy::Allow);
    if (result != TransferResult::Success) {
        throw std::runtime_error("Не удалось перевести тариф открытия счета, код: " +
            std::to_string(static_cast<int>(result)));
    }

    // сохранение счета, вклада и связи
    if (!bank.accounts.add(account) || 
        !bank.deposits.add(deposit) || 
        !bank.clientAccounts.add(clientAccount)) {
        throw std::logic_error("Не удалось сохранить новый счет");
    }

    std::printf("%llu # %llu:%llu # Account Created %llu # ",
        operationTime.date, operationTime.time.hour, operationTime.time.minute, 
        accountId);
    
    printMoney(account.balance);
    std::printf("\n");

    return true;
}
