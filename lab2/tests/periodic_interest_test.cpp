#include <catch2/catch_test_macros.hpp>

#include <limits>
#include <stdexcept>

#include <bank/DailyDepositInterest.hpp> // BankDefault
#include <bank/PeriodicInterest.hpp>
#include <types/Money.hpp>

namespace {
const DateTime eventTime{30, Time{19, 0}};

// добавление в таблицы данных
void addBankAccount(BankState& bank, Money balance) {
    REQUIRE(bank.accounts.add(Account{900, AccountType::Debit, balance, Currency::RUB}));
    REQUIRE(bank.bankAccounts.add(BankAccount{900}));
}

void addDeposit(BankState& bank, 
    unsigned long long accountId, 
    unsigned long long depositId,
    Money balance, double rate, DepositType type, bool closed = false)
{
    Account account{accountId, AccountType::Deposit, balance, Currency::RUB};
    account.closed = closed;
    REQUIRE(bank.accounts.add(account));
    REQUIRE(bank.deposits.add(Deposit{depositId, rate, type, 1, 365}));
    REQUIRE(bank.clientAccounts.add(ClientAccount{1, accountId, depositId}));
}

void addCredit(BankState& bank, unsigned long long accountId, unsigned long long creditId,
    Money balance, Money loanAmount, double rate, CreditType type, bool closed = false)
{
    Account account{accountId, AccountType::Credit, balance, Currency::RUB};
    account.closed = closed;
    REQUIRE(bank.accounts.add(account));
    REQUIRE(bank.credits.add(Credit{creditId, rate, loanAmount, type}));
    REQUIRE(bank.clientCredits.add(ClientCredit{1, accountId, creditId}));
}
} // namespace

TEST_CASE("Месячные проценты по вкладу начисляются на остаток") {
    BankState bank;
    addBankAccount(bank, 1000.000);
    addDeposit(bank, 101, 301, 1200.000, 12.0, DepositType::MonthlyRemaining);
    addDeposit(bank, 102, 302, 500.000, 12.0, DepositType::DailyRemaining);
    addDeposit(bank, 103, 303, 500.000, 12.0, DepositType::MonthlyRemaining, true); // счет вклада закрыт -> не обрабатывается 

    payPeriodicDepositInterest(bank, eventTime, DepositType::MonthlyRemaining, 12.0, false);

    // 1200 * 12% / 12 = 12
    CHECK(bank.accounts.findById(101)->balance == 1212.000); // 1200 + 12
    CHECK(bank.accounts.findById(102)->balance == 500.000);
    CHECK(bank.accounts.findById(103)->balance == 500.000);
    CHECK(bank.accounts.findById(900)->balance == 988.000); // 1000 - 12
}

TEST_CASE("Месячные проценты по вкладу Min используют дневной минимум") {
    BankState bank;
    addBankAccount(bank, 1000.000);
    addDeposit(bank, 101, 301, 1200.000, 12.0, DepositType::MonthlyMin);
    bank.accounts.findById(101)->dailyMinBalance = 900.000;

    payPeriodicDepositInterest(bank, eventTime, DepositType::MonthlyMin, 12.0, true);

    // 900 * 12% / 12 = 9
    CHECK(bank.accounts.findById(101)->balance == 1209.000);
    CHECK(bank.accounts.findById(900)->balance == 991.000);
    REQUIRE(bank.accounts.findById(101)->dailyMinBalance.has_value());
    CHECK(*bank.accounts.findById(101)->dailyMinBalance == 900.000);
}

TEST_CASE("Вклад Min требует заданного дневного минимума") {
    BankState bank;
    addBankAccount(bank, 1000.000);
    addDeposit(bank, 101, 301, 1200.000, 12.0, DepositType::MonthlyMin);

    // dailyMinBalance не указан
    CHECK_THROWS_AS(payPeriodicDepositInterest(bank, eventTime, DepositType::MonthlyMin, 12.0, true),
        std::runtime_error);
    CHECK(bank.accounts.findById(101)->balance == 1200.000);
    CHECK(bank.accounts.findById(900)->balance == 1000.000);
}

TEST_CASE("Недостаток средств банка для процентов по вкладу приводит к BankDefault") {
    BankState bank;
    addBankAccount(bank, 11.000);
    addDeposit(bank, 101, 301, 1200.000, 12.0, DepositType::MonthlyRemaining);

    // нужно 12, на лицевом счете банка только 11 -> "bank defaulted"
    CHECK_THROWS_AS(
        payPeriodicDepositInterest(bank, eventTime, DepositType::MonthlyRemaining, 12.0, false),
        BankDefault);
    CHECK(bank.accounts.findById(101)->balance == 1200.000);
    CHECK(bank.accounts.findById(900)->balance == 11.000);
}



TEST_CASE("Месячные проценты по кредиту начисляются на задолженность") {
    BankState bank;
    addBankAccount(bank, 1000.000);
    addCredit(bank, 101, 401, 200.000, 1200.000, 12.0, CreditType::Monthly);
    addCredit(bank, 102, 402, 200.000, 1200.000, 12.0, CreditType::Daily);
    addCredit(bank, 103, 403, 200.000, 1200.000, 12.0, CreditType::Monthly, true); // кредит закрыт
    addCredit(bank, 104, 404, 1200.000, 1200.000, 12.0, CreditType::Monthly);

    chargePeriodicCreditInterest(bank, eventTime, CreditType::Monthly, 12.0);

    // (1200 - 200) * 12% / 12 = 10
    CHECK(bank.accounts.findById(101)->balance == 190.000);
    CHECK(bank.accounts.findById(102)->balance == 200.000);
    CHECK(bank.accounts.findById(103)->balance == 200.000);
    CHECK(bank.accounts.findById(104)->balance == 1200.000);
    CHECK(bank.accounts.findById(900)->balance == 1010.000);
}



TEST_CASE("Периодические проценты используют переданное количество периодов в году") {
    BankState bank;
    addBankAccount(bank, 1000.000);
    addCredit(bank, 101, 401, 200.000, 1200.000, 12.0, CreditType::Quarterly);
    addDeposit(bank, 102, 302, 1200.000, 12.0, DepositType::QuarterlyRemaining);

    chargePeriodicCreditInterest(bank, eventTime, CreditType::Quarterly, 4.0);
    payPeriodicDepositInterest(bank, eventTime, DepositType::QuarterlyRemaining, 4.0, false);

    // кредит: 1000 * 12% / 4 = 30; вклад: 1200 * 12% / 4 = 36.
    CHECK(bank.accounts.findById(101)->balance == 170.000);
    CHECK(bank.accounts.findById(102)->balance == 1236.000);
    CHECK(bank.accounts.findById(900)->balance == 994.000); // 1000 + 30 - 36 = 994
}

TEST_CASE("Периодические проценты отклоняют некорректное количество периодов") {
    BankState bank;
    CHECK_THROWS_AS(chargePeriodicCreditInterest(bank, eventTime, CreditType::Monthly, 0.0),
        std::invalid_argument);
    CHECK_THROWS_AS(payPeriodicDepositInterest(bank, eventTime, DepositType::MonthlyRemaining, -1.0, false),
        std::invalid_argument);
    CHECK_THROWS_AS(chargePeriodicCreditInterest(bank, eventTime, CreditType::Monthly,
        std::numeric_limits<double>::infinity()), std::invalid_argument);
}
