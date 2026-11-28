#pragma once

#include <tables/AccountTable.hpp>
#include <tables/DepositTable.hpp>
#include <tables/CreditTable.hpp>
#include <tables/ClientTable.hpp>
#include <tables/ClientAccountTable.hpp>
#include <tables/BankAccountTable.hpp>
#include <tables/ClientCreditTable.hpp>
#include <tables/WorkPlaceTable.hpp>
#include <tables/ExchangeRateTable.hpp>

// таблицы составных данных и изменяемое состояние банковской модели
struct BankState {
    AccountTable accounts;
    DepositTable deposits;
    CreditTable credits;
    ClientTable clients;
    ClientAccountTable clientAccounts;
    BankAccountTable bankAccounts;
    ClientCreditTable clientCredits;
    WorkPlaceTable workPlaces;
    ExchangeRateTable exchangeRates;

    bool bankDayStarted = false; // получено событие начала банковского дня?
    DateTime bankDayStart{}; // фактическое начало дня: дата события, 08:00
    bool bankDayEnded = false; // получено событие конца текущего банковского дня?
    DateTime bankDayEnd{}; // фактический конец дня: дата события, 19:00
};
