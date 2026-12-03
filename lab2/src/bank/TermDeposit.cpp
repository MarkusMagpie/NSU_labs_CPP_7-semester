#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>

#include <bank/BankTariffs.hpp>
#include <bank/TermDeposit.hpp>
#include <bank/Transfer.hpp>
#include <types/Money.hpp>

namespace {
void trimTrailingSpaces(char* text) {
    std::size_t length = std::strlen(text);
    while (length > 0 && text[length - 1] == ' ') {
        text[--length] = '\0';
    }
}

std::size_t clientTypeIndex(ClientType type) {
    switch (type) {
        case ClientType::IndividualClient: return 0;
        case ClientType::VipIndividualClient: return 1;
        case ClientType::VipLegalEntity: return 3;
        case ClientType::LegalEntity:
        case ClientType::NotAClient: break;
    }
    throw std::invalid_argument("Нельзя открыть срочный вклад данному типу клиента");
}

std::size_t currencyIndex(Currency currency) {
    switch (currency) {
        case Currency::RUB: return 0;
        case Currency::YUAN: return 1;
        case Currency::USD: return 2;
        case Currency::EUR: return 3;
    }
    throw std::invalid_argument("Неизвестная валюта вклада");
}

// номер строки ставки для срока и сам срок в днях
std::size_t termIndex(const char* text, unsigned long long& days) {
    if (std::strncmp(text, "3 month", 100) == 0) { days = 90; return 0; }
    if (std::strncmp(text, "6 month", 100) == 0) { days = 182; return 1; }
    if (std::strncmp(text, "12 month", 100) == 0) { days = 365; return 2; }
    if (std::strncmp(text, "24 month", 100) == 0) { days = 730; return 3; }
    throw std::invalid_argument(std::string("Неизвестный срок вклада: ") + text);
}

template <typename TableType>
unsigned long long nextAvailableId(const TableType& table) {
    const std::size_t maxCandidate = table.size() + 1;
    auto used = std::make_unique<bool[]>(maxCandidate + 1);
    for (std::size_t i = 0; i < table.size(); ++i) {
        const unsigned long long id = table.get(i)->id;
        if (id > 0 && id <= maxCandidate) used[static_cast<std::size_t>(id)] = true;
    }
    for (std::size_t id = 1; id <= maxCandidate; ++id) {
        if (!used[id]) return static_cast<unsigned long long>(id);
    }
    throw std::logic_error("Не удалось выбрать свободный номер");
}

// лимит включает счета вкладов и кредитные счета клиента в данной валюте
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



bool makeDeposit(BankState& bank,
    unsigned long long clientId,
    const char* operation,
    DateTime operationTime)
{
    // Make Deposit # валюта # тип вклада # срок # сумма
    char currencyText[100]{};
    char depositTypeText[100]{};
    char termText[100]{};
    unsigned long long whole = 0;
    unsigned long long thousandths = 0;
    int endOffset = 0;
    const int fields = std::sscanf(operation,
        " Make Deposit # %99[a-zA-Z0-9/_ -] # %99[a-zA-Z0-9/_ -] # %99[a-zA-Z0-9/_ -] # %llu.%llu %n",
        currencyText, depositTypeText, termText, &whole, &thousandths, &endOffset);
    if (fields != 5 || endOffset == 0 || operation[endOffset] != '\0') {
        throw std::runtime_error(std::string("Некорректная операция Make Deposit: ") + operation);
    }

    trimTrailingSpaces(currencyText);
    trimTrailingSpaces(depositTypeText);
    trimTrailingSpaces(termText);
    
    const Currency currency = parseCurrency(currencyText);
    const DepositType depositType = parseDepositType(depositTypeText);
    const Money amount = moneyFromParts(whole, thousandths);
    if (amount <= 0.0) throw std::runtime_error("Сумма вклада должна быть положительной");
    unsigned long long termDays = 0;
    const std::size_t termRow = termIndex(termText, termDays);

    const Client* client = bank.clients.findById(clientId);
    if (client == nullptr) throw std::runtime_error("Клиент для открытия вклада не найден");
    const std::size_t clientIndex = clientTypeIndex(client->type);
    const std::size_t currencyRow = currencyIndex(currency);
    if (countClientAccounts(bank, clientId, currency) >= BankTariffs::accountLimits[currencyRow][clientIndex]) {
        std::printf("%llu # %llu:%llu # Client error. Active account limit reached\n",
            operationTime.date, operationTime.time.hour, operationTime.time.minute);
        return false;
    }
    
    if (bank.accounts.size() >= AccountTable::capacity ||
        bank.deposits.size() >= DepositTable::capacity ||
        bank.clientAccounts.size() >= ClientAccountTable::capacity) {
        throw std::runtime_error("Недостаточно места для открытия вклада");
    }

    const unsigned long long accountId = nextAvailableId(bank.accounts);
    const unsigned long long depositId = nextAvailableId(bank.deposits);
    Account account{accountId, AccountType::Deposit, 0.0, currency};
    account.origin = AccountOrigin::TermDeposit;
    account.dailyMinBalance = account.balance;
    Deposit deposit{depositId, BankTariffs::termDepositRates[currencyRow][termRow][clientIndex],
        depositType, operationTime.date, termDays};
    ClientAccount clientAccount{clientId, accountId, depositId};

    // клиент вносит сумму наличными на новый счет; тариф открытия вклада 0%
    const TransferResult result = depositCash(account, amount, operationTime);
    if (result != TransferResult::Success) {
        throw std::runtime_error("Не удалось внести сумму вклада, код: " + std::to_string(static_cast<int>(result)));
    }

    if (!bank.accounts.add(account) || 
        !bank.deposits.add(deposit) || 
        !bank.clientAccounts.add(clientAccount)) {
        throw std::logic_error("Не удалось сохранить срочный вклад");
    }

    std::printf("%llu # %llu:%llu # Deposit Approved # %llu\n",
        operationTime.date, operationTime.time.hour, operationTime.time.minute, 
        accountId);
    
    return true;
}
