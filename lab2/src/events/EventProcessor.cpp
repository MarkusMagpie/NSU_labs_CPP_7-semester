#include <stdexcept>

#include <types/DateTime.hpp>
#include <bank/DailyCreditInterest.hpp>
#include <bank/DailyDepositInterest.hpp>
#include <events/EventProcessor.hpp>

void processEvent(BankState& bank, const Event& event) {
    if (!isValidTime(event.timestamp.time)) {
        throw std::invalid_argument("Указано некорректное время события");
    }

    switch (event.type) {
        case EventType::StartOfBankDay:
            // это фактическое начало дня
            bank.bankDayStart = DateTime{
                event.timestamp.date, 
                Time{8, 0}
            };
            bank.bankDayStarted = true;
            bank.bankDayEnded = false;

            return;

        case EventType::EndOfBankDay:
            // Независимо от времени прихода данного события банковский день заканчивается в 19:00. 
            bank.bankDayEnd = DateTime{
                event.timestamp.date,
                Time{19, 0}
            };
            bank.bankDayEnded = true;

            // начисление процентов по кредитам в пользу лицевого счета банка в валюте кредита
            chargeDailyCreditInterest(bank, bank.bankDayEnd);

            // начисление процентов по вкладам от текущего остатка
            payDailyRemainingInterest(bank, bank.bankDayEnd);

            return;
    }

    throw std::invalid_argument("Неизвестный тип события");
}
