#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>

#include <bank/BankLookup.hpp>
#include <bank/BankTariffs.hpp>
#include <bank/Interest.hpp>
#include <bank/LoanIssue.hpp>
#include <bank/Transfer.hpp>
#include <types/Money.hpp>

namespace {
void trimTrailingSpaces(char* text) {
    std::size_t length = std::strlen(text);
    while (length > 0 && text[length - 1] == ' ') {
        text[--length] = '\0';
    }
}

// столбец таблиц: физлицо, VIP физлицо, юрлицо, VIP юрлицо
std::size_t clientTypeIndex(ClientType type) {
    switch (type) {
        case ClientType::IndividualClient: return 0;
        case ClientType::VipIndividualClient: return 1;
        case ClientType::LegalEntity: return 2;
        case ClientType::VipLegalEntity: return 3;
        case ClientType::NotAClient: break;
    }
    throw std::invalid_argument("Нельзя выдать займ данному типу клиента");
}

std::size_t currencyIndex(Currency currency) {
    switch (currency) {
        case Currency::RUB: return 0;
        case Currency::YUAN: return 1;
        case Currency::USD: return 2;
        case Currency::EUR: return 3;
    }
    throw std::invalid_argument("Неизвестная валюта займа");
}

// выбрать свободный положительный номер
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

// подсчитать незакрытые счета клиента в выбранной валюте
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

bool getLoan(BankState& bank,
    unsigned long long clientId,
    const char* operation,
    DateTime operationTime)
{
    // Get Loan # валюта # тип займа # сумма
    char currencyText[100]{};
    char creditTypeText[100]{};
    unsigned long long whole = 0;
    unsigned long long thousandths = 0;
    int endOffset = 0;
    const int fields = std::sscanf(operation,
        " Get Loan # %99[a-zA-Z0-9/_ -] # %99[a-zA-Z0-9/_ -] # %llu.%llu %n",
        currencyText, creditTypeText, &whole, &thousandths, &endOffset);
    if (fields != 4 || endOffset == 0 || operation[endOffset] != '\0') {
        throw std::runtime_error(std::string("Некорректная операция Get Loan: ") + operation);
    }

    trimTrailingSpaces(currencyText);
    trimTrailingSpaces(creditTypeText);
    
    const Currency currency = parseCurrency(currencyText);
    const CreditType creditType = parseCreditType(creditTypeText);
    const Money amount = moneyFromParts(whole, thousandths);
    if (amount <= 0.0) throw std::runtime_error("Сумма займа должна быть положительной");

    const Client* client = bank.clients.findById(clientId);
    if (client == nullptr) throw std::runtime_error("Клиент для выдачи займа не найден");

    // столбец/строка таблиц
    const std::size_t clientIndex = clientTypeIndex(client->type);
    const std::size_t currencyRow = currencyIndex(currency);

    if (countClientAccounts(bank, clientId, currency) >= BankTariffs::accountLimits[currencyRow][clientIndex]) {
        printRefusal(operationTime, "Client error. Active account limit reached");
        return false;
    }

    // отказ при превышении лимита суммы
    if (amount > BankTariffs::creditLimits[currencyRow][clientIndex]) {
        printRefusal(operationTime, "Can't process credit");
        return false;
    }

    if (bank.accounts.size() >= AccountTable::capacity ||
        bank.credits.size() >= CreditTable::capacity ||
        bank.clientCredits.size() >= ClientCreditTable::capacity) {
        throw std::runtime_error("Недостаточно места для выдачи займа");
    }

    Account* bankAccount = findBankAccountByCurrency(bank, currency);
    if (bankAccount == nullptr) throw std::runtime_error("Не найден лицевой счет банка для займа");
    const unsigned long long accountId = nextAvailableId(bank.accounts);
    const unsigned long long creditId = nextAvailableId(bank.credits);

    // Создаваемые сущности: Счет, Кредит, Долговое обязательство клиента.
    Account account{accountId, AccountType::Credit, 0.0, currency};
    account.origin = AccountOrigin::Loan;
    account.dailyMinBalance = account.balance;
    Credit credit{creditId, BankTariffs::loanRates[currencyRow][clientIndex], amount, creditType};
    ClientCredit clientCredit{clientId, accountId, creditId};

    // тариф 0.1% клиент оплачивает отдельно
    const Money fee = roundInterest(amount * 0.001);
    const TransferResult result = issueLoanCash(*bankAccount, amount, fee, operationTime);
    if (result == TransferResult::InsufficientFunds) {
        printRefusal(operationTime, "Can't process credit");
        return false;
    }
    if (result != TransferResult::Success) {
        throw std::runtime_error("Не удалось выдать займ, код: " + std::to_string(static_cast<int>(result)));
    }

    if (!bank.accounts.add(account) || 
        !bank.credits.add(credit) || 
        !bank.clientCredits.add(clientCredit)) {
        throw std::logic_error("Не удалось сохранить счет займа");
    }

    std::printf("%llu # %llu:%llu # Loan Approved %llu\n",
        operationTime.date, operationTime.time.hour, operationTime.time.minute, 
        accountId);
    
    return true;
}
