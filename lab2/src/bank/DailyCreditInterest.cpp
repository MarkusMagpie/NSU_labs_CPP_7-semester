#include <cmath>
#include <stdexcept>
#include <string>

#include <bank/BankLookup.hpp>
#include <bank/DailyCreditInterest.hpp>
#include <bank/Interest.hpp>
#include <bank/Transfer.hpp>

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
        if (creditAccount->closed) continue;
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

        // ТРАНЗАЦИЯ + ЛОГ ТРАНЗАЦИИ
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
