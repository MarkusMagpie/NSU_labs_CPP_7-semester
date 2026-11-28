#pragma once

#include <bank/BankState.hpp>

// начислить дневные проценты по кредитам;
void chargeDailyCreditInterest(BankState& bank, DateTime timestamp);
