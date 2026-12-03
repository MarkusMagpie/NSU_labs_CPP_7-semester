#include <cmath>
#include <stdexcept>
#include <string>

#include <bank/BankLookup.hpp>
#include <bank/DailyDepositInterest.hpp> // BankDefault
#include <bank/Interest.hpp>
#include <bank/PeriodicInterest.hpp>
#include <bank/Transfer.hpp>

namespace {
void checkPeriod(double periodsPerYear) {
    if (!std::isfinite(periodsPerYear) || periodsPerYear <= 0.0) {
        throw std::invalid_argument("Некорректное количество периодов в году");
    }
}
} // namespace

void chargePeriodicCreditInterest(BankState& bank, DateTime timestamp,
    CreditType type, double periodsPerYear, OverdraftPolicy overdraft)
{
    checkPeriod(periodsPerYear);

    // обход кредитов
    for (std::size_t i = 0; i < bank.credits.size(); ++i) {
        const Credit* credit = bank.credits.get(i);

        if (credit->type != type) continue;

        // поиск счета кредита по id кредита
        Account* creditAccount = findAccountByCreditId(bank, credit->id);
        if (creditAccount == nullptr) {
            throw std::runtime_error("Не найден счет кредита " + std::to_string(credit->id));
        }
        if (creditAccount->closed) continue;
        // ставка, сумма займа и баланс конечные числа
        if (!std::isfinite(credit->annualRate) || 
            credit->annualRate < 0.0 ||
            !std::isfinite(credit->loanAmount) || 
            !std::isfinite(creditAccount->balance)) {
            throw std::runtime_error("Некорректные данные кредита " + std::to_string(credit->id));
        }

        // расчет задолженности
        double debt = credit->loanAmount - creditAccount->balance;
        if (!std::isfinite(debt)) {
            throw std::overflow_error("Слишком большая задолженность по кредиту " + std::to_string(credit->id));
        }
        if (debt <= 0.0 || credit->annualRate == 0.0) continue;
        // расчет процентов
        /*
        пример:
            annualRate / 100.0  -> 12 / 100     = 0.12
            / periodsPerYear    -> 0.12 / 12    = 0.01
            debt * ставка       -> 1000 * 0.01  = 10.000
        */
        Money interest = roundInterest(debt * (credit->annualRate / 100.0) / periodsPerYear);
        if (interest == 0.0) continue;

        Account* bankAccount = findBankAccountByCurrency(bank, creditAccount->currency);
        if (bankAccount == nullptr) {
            throw std::runtime_error("Не найден лицевой счет банка для кредита " + std::to_string(credit->id));
        }
        
        // перевод расчитанных процентов банку: кредитный счет клиента -> лицевой счет банка
        TransferResult result = transfer(*creditAccount, *bankAccount, interest, timestamp, overdraft);
        if (result == TransferResult::InsufficientFunds) throw ClientDefault();
        if (result != TransferResult::Success) {
            throw std::runtime_error("Ошибка начисления процентов по кредиту " + 
                std::to_string(credit->id) +
                ", код перевода: " + 
                std::to_string(static_cast<int>(result)));
        }
    }
}

void payPeriodicDepositInterest(BankState& bank, DateTime timestamp,
    DepositType type, double periodsPerYear, 
    bool useDailyMinimum)
{
    checkPeriod(periodsPerYear);

    // обход вкладов
    for (std::size_t i = 0; i < bank.deposits.size(); ++i) {
        const Deposit* deposit = bank.deposits.get(i);

        if (deposit->type != type) continue;

        // поиск счета вклада по id вклада
        Account* depositAccount = findAccountByDepositId(bank, deposit->id);
        if (depositAccount == nullptr) {
            throw std::runtime_error("Не найден счет вклада " + std::to_string(deposit->id));
        }
        if (depositAccount->closed) continue;
        if (useDailyMinimum && !depositAccount->dailyMinBalance.has_value()) {
            throw std::runtime_error("Не задан минимальный баланс за день для вклада " + std::to_string(deposit->id));
        }

        // по ТЗ для Min используется минимальный остаток за день события
        const Money base = useDailyMinimum ? *depositAccount->dailyMinBalance : depositAccount->balance;
        if (!std::isfinite(deposit->annualRate) || deposit->annualRate < 0.0 || !std::isfinite(base)) {
            throw std::runtime_error("Некорректные данные вклада " + std::to_string(deposit->id));
        }
        if (base <= 0.0 || deposit->annualRate == 0.0) continue;

        // расчет банковской выплаты
        // пример: 1200 * (12 / 100) / 12 = 12.000
        const Money interest = roundInterest(base * (deposit->annualRate / 100.0) / periodsPerYear);
        if (interest == 0.0) continue;

        // лицевой счет банка в валюте вклада
        Account* bankAccount = findBankAccountByCurrency(bank, depositAccount->currency);
        if (bankAccount == nullptr) {
            throw std::runtime_error("Не найден лицевой счет банка для вклада " + std::to_string(deposit->id));
        }

        const TransferResult result = transfer(*bankAccount, *depositAccount, interest, timestamp);
        if (result == TransferResult::InsufficientFunds) throw BankDefault();
        if (result != TransferResult::Success) {
            throw std::runtime_error("Ошибка начисления процентов по вкладу " + 
                std::to_string(deposit->id) +
                ", код перевода: " + 
                std::to_string(static_cast<int>(result)));
        }
    }
}
