#include <cmath>
#include <stdexcept>
#include <string>

#include <BankLookup.hpp>
#include <BankRounding.hpp>
#include <DailyCreditInterest.hpp>
#include <Money.hpp>
#include <Transfer.hpp>

namespace {
// округление до тысячных
// пример: interest = 12.3456789 -> 12.346
Money roundInterest(double interest) {
    double thousandths = bankRound(interest * 1000.0); // 12.3456789 -> 12346
    // 2^53 = 9007199254740992
    if (!std::isfinite(thousandths) || 
        thousandths < 0.0 || 
        thousandths > 9007199254740992.0) {
        throw std::overflow_error("Сумма процентов выходит за допустимый диапазон");
    }
    // тысячные -> целое число
    auto units = static_cast<unsigned long long>(thousandths);

    return moneyFromParts(units / 1000, units % 1000);
}
} // namespace

void chargeDailyCreditInterest(BankState& bank, DateTime timestamp) {
    for (std::size_t i = 0; i < bank.credits.size(); ++i) {
        const Credit* credit = bank.credits.get(i);
        if (credit->type != CreditType::Daily) {
            continue;
        }

        // поиск банковского счета кредита по id кредита
        Account* creditAccount = findAccountByCreditId(bank, credit->id);
        if (creditAccount == nullptr) {
            throw std::runtime_error("не был найден банковский счет кредита " + std::to_string(credit->id));
        }
        if (!std::isfinite(credit->annualRate) || 
            credit->annualRate < 0.0 ||
            !std::isfinite(credit->loanAmount) || 
            !std::isfinite(creditAccount->balance)) {
            throw std::runtime_error("Некорректные данные кредита " + std::to_string(credit->id));
        }

        // разница между суммой займа и текущим остатком на счете займа, > 0
        double debt = credit->loanAmount - creditAccount->balance;
        if (!std::isfinite(debt)) {
            throw std::overflow_error("Слишком большая задолженность по кредиту " + std::to_string(credit->id));
        }
        if (debt <= 0.0 || credit->annualRate == 0.0) {
            continue;
        }

        const Money interest = roundInterest(debt * (credit->annualRate / 100.0) / 365.0);
        if (interest == 0.0) {
            continue;
        }

        // смотрю у банковского счета используемую валюту и ищу лицевой счет банка с такой же (на него буду зачислять)
        Account* bankAccount = findBankAccountByCurrency(bank, creditAccount->currency);
        if (bankAccount == nullptr) {
            throw std::runtime_error("не найден лицевой счет банка для кредита " + std::to_string(credit->id));
        }

        // ! допуск отрицательного баланса счета кредита
        const TransferResult result = transfer(*creditAccount, *bankAccount, interest, timestamp, 
            OverdraftPolicy::Allow);
        if (result != TransferResult::Success) {
            throw std::runtime_error("Ошибка начисления процентов по кредиту " + 
                std::to_string(credit->id) + 
                ", код перевода: " + 
                std::to_string(static_cast<int>(result)));
        }
    }
}
