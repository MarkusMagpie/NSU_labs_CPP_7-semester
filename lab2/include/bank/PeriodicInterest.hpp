#pragma once

#include <bank/BankState.hpp>

// начислить проценты по кредитам указанного типа за период (годовая ставка / periodsPerYear)
void chargePeriodicCreditInterest(BankState& bank, DateTime timestamp,
    CreditType type, double periodsPerYear);

// начислить проценты по вкладам указанного типа на остаток или дневной минимум
void payPeriodicDepositInterest(BankState& bank, DateTime timestamp,
    DepositType type, double periodsPerYear, bool useDailyMinimum);
