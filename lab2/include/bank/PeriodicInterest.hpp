#pragma once

#include <bank/BankState.hpp>
#include <bank/Transfer.hpp>
#include <stdexcept>

// клиент не может оплатить проценты по кредиту
class ClientDefault : public std::runtime_error {
public:
    ClientDefault() : std::runtime_error("Client defaulted") {}
};

// начислить проценты по кредитам указанного типа за период (годовая ставка / periodsPerYear)
void chargePeriodicCreditInterest(BankState& bank, DateTime timestamp,
    CreditType type, double periodsPerYear, OverdraftPolicy overdraft = OverdraftPolicy::Allow);

// начислить проценты по вкладам указанного типа на остаток или дневной минимум
void payPeriodicDepositInterest(BankState& bank, DateTime timestamp,
    DepositType type, double periodsPerYear, bool useDailyMinimum);
