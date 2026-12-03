#pragma once

#include <bank/BankState.hpp>

// обменять наличную валюту клиента; false означает отказ в обмене
bool exchangeCurrency(BankState& bank, const char* operation, DateTime operationTime);
