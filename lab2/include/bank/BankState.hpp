#pragma once

#include <memory>
#include <optional>

#include <tables/AccountTable.hpp>
#include <tables/DepositTable.hpp>
#include <tables/CreditTable.hpp>
#include <tables/ClientTable.hpp>
#include <tables/ClientAccountTable.hpp>
#include <tables/BankAccountTable.hpp>
#include <tables/ClientCreditTable.hpp>
#include <tables/WorkPlaceTable.hpp>
#include <tables/ExchangeRateTable.hpp>
#include <bank/WorkPlaceState.hpp>
#include <bank/AppealQueue.hpp>

// таблицы составных данных и изменяемое состояние банковской модели
struct BankState {
    AccountTable accounts;
    DepositTable deposits;
    CreditTable credits;
    ClientTable clients;
    Table<DebitCardApplication> debitCardApplications; // заявки на дебетовые карты
    Table<CreditCardApplication> creditCardApplications; // заявки на кредитные карты
    ClientAccountTable clientAccounts;
    BankAccountTable bankAccounts;
    ClientCreditTable clientCredits;
    WorkPlaceTable workPlaces;
    WorkPlaceStateTable workPlaceStates; // состояние отдельных рабочих мест
    AppealQueue appealQueue; // ожидающие личные обращения
    std::unique_ptr<WorkPlaceAssignment[]> activeAssignments = std::make_unique<WorkPlaceAssignment[]>(WorkPlaceStateTable::capacity); // назначенные на места обращения
    ExchangeRateTable exchangeRates;

    bool bankDayStarted = false; // получено событие начала банковского дня?
    DateTime bankDayStart{}; // фактическое начало дня: дата события, 08:00
    bool bankDayEnded = false; // получено событие конца текущего банковского дня?
    DateTime bankDayEnd{}; // фактический конец дня: дата события, 19:00
    
    std::optional<DateTime> serviceClock; // время до которого программа обработала обслуживание
    std::optional<Date> pendingWorkPlaceReport; // день, статистика которого еще ожидает завершения обслуживания
};
