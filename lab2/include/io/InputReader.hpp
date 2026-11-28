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
#include <events/Event.hpp>

// чтение таблиц из stdin в пустые таблицы
void readAccounts(AccountTable& accounts);
void readDeposits(DepositTable& deposits);
void readCredits(CreditTable& credits);
void readClients(ClientTable& clients);
void readClientAccounts(ClientAccountTable& clientAccounts);
void readBankAccounts(BankAccountTable& bankAccounts);
void readClientCredits(ClientCreditTable& clientCredits);
void readWorkPlaces(WorkPlaceTable& workPlaces);
void readExchangeRates(ExchangeRateTable& exchangeRates);

// чтение следующего известного события
bool readEvent(Event& event);
