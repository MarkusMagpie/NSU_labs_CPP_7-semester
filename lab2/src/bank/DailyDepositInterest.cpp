#include <cmath>
#include <stdexcept>
#include <string>

#include <bank/BankLookup.hpp>
#include <bank/DailyDepositInterest.hpp>
#include <bank/Interest.hpp>
#include <bank/Transfer.hpp>

void payDailyRemainingInterest(BankState& bank, DateTime timestamp) {
    for (std::size_t i = 0; i < bank.deposits.size(); ++i) {
        const Deposit* deposit = bank.deposits.get(i);
        if (deposit->type != DepositType::DailyRemaining) {
            continue;
        }

        // поиск счета депозита по id депозита
        Account* depositAccount = findAccountByDepositId(bank, deposit->id);
        if (depositAccount == nullptr) {
            throw std::runtime_error("Не найден счет вклада " + std::to_string(deposit->id));
        }
        if (depositAccount->closed) continue;
        if (!std::isfinite(deposit->annualRate) || 
            deposit->annualRate < 0.0 ||
            !std::isfinite(depositAccount->balance)) {
            throw std::runtime_error("Некорректные данные вклада " + std::to_string(deposit->id));
        }
        if (depositAccount->balance <= 0.0 || deposit->annualRate == 0.0) {
            continue;
        }

        const Money interest = roundInterest(depositAccount->balance * (deposit->annualRate / 100.0) / 365.0);
        if (interest == 0.0) {
            continue;
        }

        // смотрю у банковского счета используемую валюту и ищу лицевой счет банка с такой же (с него буду брать деньги на счет депозита)
        Account* bankAccount = findBankAccountByCurrency(bank, depositAccount->currency);
        if (bankAccount == nullptr) {
            throw std::runtime_error("Не найден лицевой счёт банка для вклада " + std::to_string(deposit->id));
        }

        // ТРАНЗАЦИЯ + ЛОГ ТРАНЗАЦИИ
        const TransferResult result = transfer(*bankAccount, *depositAccount, interest, timestamp);
        /*
        Если выполнить перевод с лицевого счета банка невозможно из-за нехватки средств то программа должна 
            вывести сообщение Банковский дефолт (Bank defaulted)
        */
        if (result == TransferResult::InsufficientFunds) {
            throw BankDefault();
        }
        if (result != TransferResult::Success) {
            throw std::runtime_error("Ошибка начисления процентов по вкладу " + 
                std::to_string(deposit->id) +
                ", код перевода: " + 
                std::to_string(static_cast<int>(result)));
        }
    }
}

void payDailyMinInterest(BankState& bank, DateTime timestamp) {
    for (std::size_t i = 0; i < bank.deposits.size(); ++i) {
        const Deposit* deposit = bank.deposits.get(i);
        if (deposit->type != DepositType::DailyMin) {
            continue;
        }

        // поиск счета депозита по id депозита
        Account* depositAccount = findAccountByDepositId(bank, deposit->id);
        if (depositAccount == nullptr) {
            throw std::runtime_error("Не найден счет вклада " + std::to_string(deposit->id));
        }
        if (depositAccount->closed) continue;
        if (!depositAccount->dailyMinBalance.has_value()) {
            throw std::runtime_error("Не задан минимальный баланс за день для вклада " + std::to_string(deposit->id));
        }

        // проценты считаются от минимального остатка на счете за день
        Money minBalance = *depositAccount->dailyMinBalance;
        if (!std::isfinite(deposit->annualRate) ||
            deposit->annualRate < 0.0 ||
            !std::isfinite(minBalance)) {
            throw std::runtime_error("Некорректные данные вклада " + std::to_string(deposit->id));
        }
        if (minBalance <= 0.0 || deposit->annualRate == 0.0) {
            continue;
        }

        const Money interest = roundInterest(minBalance * (deposit->annualRate / 100.0) / 365.0);
        if (interest == 0.0) {
            continue;
        }

        // ищу лицевой счет банка в валюте счета депозита
        Account* bankAccount = findBankAccountByCurrency(bank, depositAccount->currency);
        if (bankAccount == nullptr) {
            throw std::runtime_error("Не найден лицевой счёт банка для вклада " + std::to_string(deposit->id));
        }

        // ТРАНЗАЦИЯ + ЛОГ ТРАНЗАКЦИИ
        const TransferResult result = transfer(*bankAccount, *depositAccount, interest, timestamp);
        if (result == TransferResult::InsufficientFunds) {
            throw BankDefault();
        }
        if (result != TransferResult::Success) {
            throw std::runtime_error("Ошибка начисления процентов по вкладу " +
                std::to_string(deposit->id) +
                ", код перевода: " +
                std::to_string(static_cast<int>(result)));
        }
    }
}
