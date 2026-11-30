#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

#include <types/DateTime.hpp>
#include <bank/BalanceInquiry.hpp>
#include <bank/DailyCreditInterest.hpp>
#include <bank/DailyDepositInterest.hpp>
#include <events/EventProcessor.hpp>
#include <events/OperationType.hpp>

namespace {
// поиск клиента по обращению appeal
const Client* findAppealClient(const BankState& bank, const PersonalAppeal& appeal) {
    const Client* found = nullptr;
    
    // обход таблицы клиентов
    for (std::size_t i = 0; i < bank.clients.size(); ++i) {
        const Client* client = bank.clients.get(i);
        // фл
        const bool individual = 
            client->type == ClientType::IndividualClient || 
            client->type == ClientType::VipIndividualClient;
        // юл
            const bool legalEntity = 
            client->type == ClientType::LegalEntity || 
            client->type == ClientType::VipLegalEntity;
        
        const bool matchingKind = 
            (individual && std::strncmp(appeal.clientKind, "Individual", 100) == 0) ||
            (legalEntity && std::strncmp(appeal.clientKind, "Legal Entity", 100) == 0);
        
        if (matchingKind && std::strncmp(client->name, appeal.name, 100) == 0) {
            if (found != nullptr) {
                throw std::runtime_error("Найдено несколько клиентов с именем " + std::string(appeal.name));
            }

            // совпала и категория клиента и его имя с входящим appeal
            found = client;
        }
    }

    return found;
}

// обработка операции "Узнать баланс счёта accountId"
void processBalanceInquiry(BankState& bank, const PersonalAppeal& appeal, 
    const char* operation, DateTime operationTime) 
{
    unsigned long long accountId = 0;
    int endOffset = 0;

    // Формат операции: “Balance Inquiry # %llu”, где модификатор формата - номер счета.
    if (std::sscanf(operation, " Balance Inquiry # %llu %n", &accountId, &endOffset) != 1 || operation[endOffset] != '\0') {
        throw std::runtime_error(std::string("Некорректная операция Balance Inquiry: ") + operation);
    }

    const Client* client = findAppealClient(bank, appeal);
    if (client == nullptr) {
        throw std::runtime_error(std::string("Клиент не найден: ") + appeal.name);
    }

    // TODO: учитывать очередь и закрытие банка в 19:00 / рабочие места(?)

    const BalanceInquiryResult result = inquireBalance(bank, client->id, accountId);
    switch (result.status) {
        case BalanceInquiryStatus::Success:
            printBalanceInquiry(operationTime, accountId, result.balance);
            break;
        case BalanceInquiryStatus::UnknownAccount:
            std::printf("%llu # %llu:%llu # Client error. Unknown account\n",
                operationTime.date, operationTime.time.hour, operationTime.time.minute);
            break;
        case BalanceInquiryStatus::AccessDenied:
            std::printf("%llu # %llu:%llu # Client error. Access denied\n",
                operationTime.date, operationTime.time.hour, operationTime.time.minute);
            break;
    }
}

void processPersonalAppeal(BankState& bank, const Event& event) {
    const PersonalAppeal& appeal = event.personalAppeal;
    DateTime operationTime = event.timestamp;

    // обхожу количество операций которое было указано
    for (unsigned long long i = 0; i < appeal.operationCount; ++i) {
        const char* operation = appeal.operations[i].text;

        switch (parseOperationType(operation)) {
            case OperationType::BalanceInquiry:
                processBalanceInquiry(bank, appeal, operation, operationTime);
                // + 5 минут к началу операции
                operationTime = addMinutes(operationTime, 5);
                break;
            case OperationType::CreateAccount:
            case OperationType::CloseAccount:
            case OperationType::WithdrawFunds:
            case OperationType::TopUpFunds:
            case OperationType::GetLoan:
            case OperationType::RequestCreditCard:
            case OperationType::GetCreditCard:
            case OperationType::MakeDeposit:
            case OperationType::RequestDebitCard:
            case OperationType::GetDebitCard:
            case OperationType::CurrencyExchange:
                throw std::runtime_error(std::string("Операция пока не реализована: ") + operation);
        }
    }
}
} // namespace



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

            // в начале дня текущий баланс становится и минимальным
            for (std::size_t i = 0; i < bank.accounts.size(); ++i) {
                Account* account = bank.accounts.get(i);
                account->dailyMinBalance = account->balance;
            }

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

            // начисление процентов по вкладам от минимального остатка за день
            payDailyMinInterest(bank, bank.bankDayEnd);

            // TODO: обработка еще оставшихся клиентов, статистика по рабочим местам

            return;

        case EventType::PersonalAppeal:
            processPersonalAppeal(bank, event);
            return;
    }

    throw std::invalid_argument("Неизвестный тип события");
}
