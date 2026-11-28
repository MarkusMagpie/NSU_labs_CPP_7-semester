#pragma once

#include <BankState.hpp>

// начислить дневные проценты по кредитам;
void chargeDailyCreditInterest(BankState& bank, DateTime timestamp);
