#pragma once

#include <stdexcept>

#include <bank/BankState.hpp>

// банк не может выплатить проценты со своего лицевого счета
class BankDefault : public std::runtime_error {
public:
    BankDefault() : std::runtime_error("Bank defaulted") {}
};

// начислить проценты по вкладам Compounded Daily Remaining
void payDailyRemainingInterest(BankState& bank, DateTime timestamp);

// начислить проценты по вкладам Compounded Daily Min
void payDailyMinInterest(BankState& bank, DateTime timestamp);
