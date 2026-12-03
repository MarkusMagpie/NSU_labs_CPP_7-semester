#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

#include <types/DateTime.hpp>
#include <bank/BalanceInquiry.hpp>
#include <bank/AccountOpening.hpp>
#include <bank/AccountClosure.hpp>
#include <bank/CurrencyExchange.hpp>
#include <bank/LoanIssue.hpp>
#include <bank/TermDeposit.hpp>
#include <bank/AccountTopUp.hpp>
#include <bank/AccountWithdrawal.hpp>
#include <bank/DebitCardApplication.hpp>
#include <bank/CreditCardApplication.hpp>
#include <bank/DailyCreditInterest.hpp>
#include <bank/DailyDepositInterest.hpp>
#include <bank/PeriodicInterest.hpp>
#include <events/EventProcessor.hpp>
#include <events/OperationType.hpp>

namespace {
// поиск клиента по обращению appeal
const Client* findAppealClient(const BankState& bank, const PersonalAppealInput& appeal) {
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
bool processBalanceInquiry(BankState& bank, const PersonalAppealInput& appeal,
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

    const BalanceInquiryResult result = inquireBalance(bank, client->id, accountId);
    switch (result.status) {
        case BalanceInquiryStatus::Success:
            printBalanceInquiry(operationTime, accountId, result.balance);
            return true;
        case BalanceInquiryStatus::UnknownAccount:
            std::printf("%llu # %llu:%llu # Client error. Unknown account\n",
                operationTime.date, operationTime.time.hour, operationTime.time.minute);
            return false;
        case BalanceInquiryStatus::AccessDenied:
            std::printf("%llu # %llu:%llu # Client error. Access denied\n",
                operationTime.date, operationTime.time.hour, operationTime.time.minute);
            return false;
        case BalanceInquiryStatus::AccountClosed:
            std::printf("%llu # %llu:%llu # Account closed\n",
                operationTime.date, operationTime.time.hour, operationTime.time.minute);
            return false;
    }
    throw std::logic_error("Неизвестный результат запроса баланса");
}

/* --- старый обработчик - выполнял операции сразу без очереди --- */
// [[maybe_unused]] void processPersonalAppeal(BankState& bank, const Event& event) {
//     const PersonalAppealInput& appeal = event.personalAppeal;
//     DateTime operationTime = event.timestamp;

//     // обхожу количество операций которое было указано
//     for (unsigned long long i = 0; i < appeal.operationCount; ++i) {
//         const char* operation = appeal.operations[i].text;

//         switch (parseOperationType(operation)) {
//             case OperationType::BalanceInquiry:
//                 processBalanceInquiry(bank, appeal, operation, operationTime);
//                 // + 5 минут к началу операции
//                 operationTime = addMinutes(operationTime, 5);
//                 break;
//             case OperationType::CreateAccount:
//             case OperationType::CloseAccount:
//             case OperationType::WithdrawFunds:
//             case OperationType::TopUpFunds:
//             case OperationType::GetLoan:
//             case OperationType::RequestCreditCard:
//             case OperationType::GetCreditCard:
//             case OperationType::MakeDeposit:
//             case OperationType::RequestDebitCard:
//             case OperationType::GetDebitCard:
//             case OperationType::CurrencyExchange:
//                 throw std::runtime_error(std::string("Операция пока не реализована: ") + operation);
//         }
//     }
// }
/* --------------------------------------------------------------- */

// назначить ожидающих посетителей свободным подходящим им рабочим местам
// (попытка найти свободные места для клиентов уже находящихся в очереди)
void assignWaitingAppeals(BankState& bank, DateTime startTime) {
    // новых ожидающих посетителей после закрытия не назначать
    if (bank.bankDayEnded || startTime.time.hour >= 19) {
        return;
    }

    // обход состояний отдельных рабочих мест
    for (std::size_t i = 0; i < bank.workPlaceStates.size(); ++i) {
        WorkPlaceState* workPlace = bank.workPlaceStates.get(i);
        // занятые места не могут быть выданы -> скип
        if (workPlace->busy) {
            continue;
        }

        if (bank.activeAssignments[i].appeal) {
            throw std::logic_error("У свободного рабочего места осталось активное обращение");
        }

        // assignNext() ищет первое ожидающее обращение (appeal) которому подходит тип workPlace если оно свободно
        WorkPlaceAssignment assignment = bank.appealQueue.assignNext(*workPlace);
        if (assignment.appeal) {
            const char* operation = assignment.appeal->appeal.operations[assignment.operationIndex].text;
            assignment.startTime = startTime;
            assignment.finishTime = addMinutes(startTime, operationDurationMinutes(parseOperationType(operation)));
            bank.activeAssignments[i] = std::move(assignment);
        }
    }
}

// найти ближайшее завершение услуги среди уже назначенных услуг
/*
    пример: 
        рабочее место 0 - закончится в 10:05
        рабочее место 1 - закончится в 10:03
        рабочее место 2 - свободно
    функция запишет:
        finishTime = 10:03;
        index = 1;
*/
bool nextServiceFinish(const BankState& bank, DateTime& finishTime, std::size_t& index) {
    bool found = false;

    // просмотр уже назначенных услуг и найти ту которая закончится раньше остальных
    for (std::size_t i = 0; i < bank.workPlaceStates.size(); ++i) {
        const WorkPlaceAssignment& assignment = bank.activeAssignments[i];
        if (assignment.appeal && (!found || compareDateTime(assignment.finishTime, finishTime) < 0)) {
            finishTime = assignment.finishTime;
            index = i;

            found = true;
        }
    }

    return found;
}

// завершить одну услугу - выбирается обработчик операции
// index - номер элемента в bank.activeAssignments который вернул nextServiceFinish()
void completeService(BankState& bank, std::size_t index) {
    WorkPlaceAssignment& assignment = bank.activeAssignments[index];
    PersonalAppealState& waiting = *assignment.appeal;

    const unsigned long long completedIndex = assignment.operationIndex;
    const char* operation = waiting.appeal.operations[completedIndex].text;
    
    bool success = false;
    switch (parseOperationType(operation)) {
        case OperationType::BalanceInquiry:
            // обработка услуги/операции "Узнать баланс счета accountId"
            success = processBalanceInquiry(bank, waiting.appeal, operation, assignment.finishTime);
            break;
        case OperationType::CreateAccount: {
            const Client* client = findAppealClient(bank, waiting.appeal);
            if (client == nullptr) {
                throw std::runtime_error(std::string("Клиент не найден: ") + waiting.appeal.name);
            }
            
            success = createAccount(bank, client->id, operation, assignment.finishTime);
            break;
        }
        case OperationType::CloseAccount: {
            const Client* client = findAppealClient(bank, waiting.appeal);
            if (client == nullptr) {
                throw std::runtime_error(std::string("Клиент не найден: ") + waiting.appeal.name);
            }
            success = closeAccount(bank, client->id, operation, assignment.finishTime);
            break;
        }
        case OperationType::TopUpFunds: {
            const Client* client = findAppealClient(bank, waiting.appeal);
            if (client == nullptr) {
                throw std::runtime_error(std::string("Клиент не найден: ") + waiting.appeal.name);
            }

            success = topUpAccount(bank, client->id, operation, assignment.finishTime);
            break;
        }
        case OperationType::WithdrawFunds: {
            const Client* client = findAppealClient(bank, waiting.appeal);
            if (client == nullptr) {
                throw std::runtime_error(std::string("Клиент не найден: ") + waiting.appeal.name);
            }
            success = withdrawFunds(bank, client->id, operation, assignment.finishTime);
            break;
        }
        case OperationType::CurrencyExchange:
            success = exchangeCurrency(bank, operation, assignment.finishTime);
            break;
        case OperationType::GetLoan: {
            const Client* client = findAppealClient(bank, waiting.appeal);
            if (client == nullptr) {
                throw std::runtime_error(std::string("Клиент не найден: ") + waiting.appeal.name);
            }

            success = getLoan(bank, client->id, operation, assignment.finishTime);
            break;
        }
        case OperationType::MakeDeposit: {
            const Client* client = findAppealClient(bank, waiting.appeal);
            if (client == nullptr) {
                throw std::runtime_error(std::string("Клиент не найден: ") + waiting.appeal.name);
            }

            success = makeDeposit(bank, client->id, operation, assignment.finishTime);
            break;
        }
        case OperationType::RequestDebitCard: {
            const Client* client = findAppealClient(bank, waiting.appeal);
            if (client == nullptr) {
                throw std::runtime_error(std::string("Клиент не найден: ") + waiting.appeal.name);
            }

            requestDebitCard(bank, client->id, operation, assignment.finishTime);
            success = true;
            break;
        }
        case OperationType::RequestCreditCard: {
            const Client* client = findAppealClient(bank, waiting.appeal);
            if (client == nullptr) {
                throw std::runtime_error(std::string("Клиент не найден: ") + waiting.appeal.name);
            }

            requestCreditCard(bank, client->id, operation, assignment.finishTime);
            success = true;
            break;
        }
        case OperationType::GetDebitCard: {
            const Client* client = findAppealClient(bank, waiting.appeal);
            if (client == nullptr) {
                throw std::runtime_error(std::string("Клиент не найден: ") + waiting.appeal.name);
            }

            // обработка операции "Получение дебетовой карты"
            success = getDebitCard(bank, client->id, operation, waiting.arrivalTime, assignment.finishTime);
            break;
        }
        case OperationType::GetCreditCard: {
            const Client* client = findAppealClient(bank, waiting.appeal);
            if (client == nullptr) {
                throw std::runtime_error(std::string("Клиент не найден: ") + waiting.appeal.name);
            }

            // обработка операции "Получение кредитной карты"
            success = getCreditCard(bank, client->id, operation, waiting.arrivalTime, assignment.finishTime);
            break;
        }
    }
    // обновление статуса операции
    waiting.operationStatuses[completedIndex] = success ? 
        AppealOperationStatus::Completed : 
        AppealOperationStatus::Rejected;

    // обход оставшихся операций услуги
    for (unsigned long long i = 0; i < waiting.appeal.operationCount; ++i) {
        if (waiting.operationStatuses[i] != AppealOperationStatus::Pending) {
            continue;
        }

        const char* nextOperation = waiting.appeal.operations[i].text;

        const OperationType nextType = parseOperationType(nextOperation);
        // см. таблицу стр. 16 - юр лицам услуги "Заявка на кредитную карту", получение кредитной карты, обмен валюты, открытие вклада не оказываются
        const Client* client = findAppealClient(bank, waiting.appeal);
        if ((nextType == OperationType::RequestCreditCard || 
            nextType == OperationType::GetCreditCard ||
            nextType == OperationType::CurrencyExchange ||
            nextType == OperationType::MakeDeposit) &&
            client != nullptr && client->type == ClientType::LegalEntity) 
        {
            waiting.operationStatuses[i] = AppealOperationStatus::Rejected;
            std::printf("%llu # %llu:%llu # Service not available\n",
                assignment.finishTime.date, assignment.finishTime.time.hour, assignment.finishTime.time.minute);
            continue;
        }

        // ПЕРЕХОД МЕЖДУ РАБОЧИМИ МЕСТАМИ
        /* --- если следующая услуга требует другого рабочего места -> клиент повторно встает в очередь --- */
        // определить место для следующей операции
        WorkPlaceType requiredWorkPlace;
        if (nextType == OperationType::CurrencyExchange) {
            // обмен валюты -> обменный пункт
            requiredWorkPlace = WorkPlaceType::CurrencyExchange;
        } else if (nextType == OperationType::TopUpFunds ||
            nextType == OperationType::WithdrawFunds ||
            nextType == OperationType::GetLoan) {
            // пополнение, снятие и выдача займа -> касса
            requiredWorkPlace = WorkPlaceType::CashDesk;
        } else if (client != nullptr &&
            (client->type == ClientType::VipIndividualClient ||
             client->type == ClientType::VipLegalEntity)) {
            // остальные операции VIP клиента -> VIP менеджер
            requiredWorkPlace = WorkPlaceType::VipClientManager;
        } else {
            // остальные операции обычного клиента -> окно обращений
            requiredWorkPlace = WorkPlaceType::ClientManager;
        }
        
        if (assignment.workPlace->type != requiredWorkPlace) {
            if (client == nullptr) throw std::runtime_error("Клиент для перехода к другому месту не найден");
            
            /*
            если обслуживание на текущем месте закончилось после закрытия и для следующей операции нужен переход, 
                то оставшиеся операции помечаются отклоненными
            */
            if (assignment.finishTime.time.hour >= 19 || bank.bankDayEnded) {
                for (unsigned long long j = 0; j < waiting.appeal.operationCount; ++j) {
                    if (waiting.operationStatuses[j] == AppealOperationStatus::Pending) {
                        waiting.operationStatuses[j] = AppealOperationStatus::Rejected;
                    }
                }
                std::printf("%llu # %llu:%llu # Bank is closing at 19:00\n",
                    assignment.finishTime.date, assignment.finishTime.time.hour, assignment.finishTime.time.minute);
                break;
            }

            // повторная постановка в очередь
            waiting.status = AppealStatus::Waiting;
            EnqueueAppealResult result = bank.appealQueue.enqueue(assignment.appeal, client->type);

            if (result != EnqueueAppealResult::Success) {
                throw std::runtime_error("Не удалось поставить обращение в очередь другого рабочего места");
            }

            ++assignment.workPlace->servedToday;
            ++assignment.workPlace->servedThisYear;
            assignment.workPlace->busy = false;
            assignment = WorkPlaceAssignment{};
            
            return;
        }
        /* ------------------------------------------------------------------------------------------------ */
        const unsigned long long duration = operationDurationMinutes(nextType);

        // операции у обращения еще есть -> рано освобождать место
        assignment.operationIndex = i;
        assignment.startTime = assignment.finishTime;
        assignment.finishTime = addMinutes(assignment.startTime, duration); // длительность зависит от операции
        waiting.operationStatuses[i] = AppealOperationStatus::InProgress;

        return;
    }

    // операций больше нет -> освобождает место
    waiting.status = AppealStatus::Finished;
    ++assignment.workPlace->servedToday;
    ++assignment.workPlace->servedThisYear;
    assignment.workPlace->busy = false;
    assignment = WorkPlaceAssignment{};
}

// если все обслуживаемые посетители ушли то нужно вывести отложенную статистику закрытого дня
void printPendingWorkPlaceReport(BankState& bank) {
    if (!bank.pendingWorkPlaceReport) {
        return;
    }

    for (std::size_t i = 0; i < bank.workPlaceStates.size(); ++i) {
        if (bank.activeAssignments[i].appeal) {
            return;
        }
    }

    printWorkPlaceDailyStats(bank.workPlaceStates, *bank.pendingWorkPlaceReport);
    bank.pendingWorkPlaceReport.reset();
}

/*
продвинуть обслуживание до заданного времени until
пример: 
    10:00 - клиент А занимает рабочее место, окончание в 10:05
    10:01 - клиент Б встает в очередь рабочего места
    10:10 - нужно продвинуть время
в advanceServices():
    10:05 - завершается А, место освобождается
    10:05 - Б назначается на место, окончание в 10:10
    10:10 - завершается Б
*/
void advanceServices(BankState& bank, DateTime until) {
    if (bank.serviceClock && compareDateTime(until, *bank.serviceClock) < 0) {
        throw std::runtime_error("События вне хронологического порядка не поддерживаются");
    }

    DateTime finishTime{};
    std::size_t index = 0;
    /*
    найти ближайшее завершение услуги
    если оно наступает <= until - завершить эту услугу (по index)
    попытаться назначить ожидающих посетителей на свободные подходящие им рабочие местаа
    повторять пока есть подходящие завершения услуг
    */
    while (nextServiceFinish(bank, finishTime, index) && compareDateTime(finishTime, until) <= 0) {
        completeService(bank, index);
        assignWaitingAppeals(bank, finishTime);
        printPendingWorkPlaceReport(bank);
    }
    
    // обсулуживание обработано до until
    bank.serviceClock = until;
}

// добавить личное обращение event.personalAppeal в очередь личных обращений
void enqueuePersonalAppeal(BankState& bank, Event& event) {
    if (event.personalAppeal.operationCount == 0) {
        return;
    }

    // поиск клиента по обращению event.personalAppeal
    const Client* client = findAppealClient(bank, event.personalAppeal);
    if (client == nullptr) {
        throw std::runtime_error(std::string("Клиент не найден: ") + event.personalAppeal.name);
    }

    // создан объект личного обращения для очереди
    auto appeal = std::make_unique<PersonalAppealState>(event.timestamp, std::move(event.personalAppeal));
    
    // недоступная первая услуга не должна прерывать остальные услуги обращения
    for (unsigned long long i = 0; i < appeal->appeal.operationCount; ++i) {
        const OperationType type = parseOperationType(appeal->appeal.operations[i].text);
        if ((type != OperationType::RequestCreditCard && 
            type != OperationType::GetCreditCard &&
            type != OperationType::CurrencyExchange && 
            type != OperationType::MakeDeposit) ||
            client->type != ClientType::LegalEntity) {
            break;
        }

        // теперь внутри цикла обрабатывается только случай недоступной услуги

        appeal->operationStatuses[i] = AppealOperationStatus::Rejected;
        std::printf("%llu # %llu:%llu # Service not available\n",
            event.timestamp.date, event.timestamp.time.hour, event.timestamp.time.minute);

        if (i + 1 == appeal->appeal.operationCount) return;
    }
    
    const EnqueueAppealResult result = bank.appealQueue.enqueue(appeal, client->type);

    switch (result) {
        case EnqueueAppealResult::Success:
            break;
        case EnqueueAppealResult::Full:
            throw std::runtime_error("Очередь личных обращений заполнена");
        case EnqueueAppealResult::InvalidAppeal:
            throw std::runtime_error("Некорректное личное обращение для очереди");
        case EnqueueAppealResult::UnsupportedClient:
            throw std::runtime_error("Тип клиента пока не поддерживается очередью");
        case EnqueueAppealResult::UnsupportedOperation:
            throw std::runtime_error("Операция пока не поддерживается очередью");
    }

    // назначить ожидающих посетителей свободным подходящим им рабочим местам
    /*
    например если 2 клиента имеют одинаковые обращения но у одного время обращения 10:00 а у другого 10:01, то
        первый получит первый сразу получит место, а второй будет ждать (если рабочее место одно).
    */
    assignWaitingAppeals(bank, event.timestamp);
}

// в 19:00 отказать посетителям которые все еще ожидают обслуживания (ОЖИДАЮТ != ОБСЛУЖИВАЮТСЯ)
void rejectWaitingAppeals(BankState& bank, DateTime closingTime) {
    // пока есть ожидающие обращения из очереди чтобы их забрать (не назначая места обработки) писать всех их операциям статус Rejected
    while (auto appeal = bank.appealQueue.takeNext()) {
        for (unsigned long long i = 0; i < appeal->appeal.operationCount; ++i) {
            if (appeal->operationStatuses[i] == AppealOperationStatus::Pending) {
                appeal->operationStatuses[i] = AppealOperationStatus::Rejected;
            }
        }

        appeal->status = AppealStatus::Finished; // <- статус обращения

        std::printf("%llu # %llu:%llu # Bank is closing at 19:00\n", 
            closingTime.date, closingTime.time.hour, closingTime.time.minute);
    }
}
} // namespace



void processEvent(BankState& bank, Event& event) {
    if (!isValidTime(event.timestamp.time)) {
        throw std::invalid_argument("Указано некорректное время события");
    }

    /* ----------------------------------------------------------------------------------------------------- */
    // определить время до которого нужно продвинуть обслуживание
    DateTime effectiveTime = event.timestamp;
    if (event.type == EventType::StartOfBankDay) {
        effectiveTime.time = Time{8, 0};
    } else if (event.type == EventType::EndOfBankDay) {
        effectiveTime.time = Time{19, 0};
    }
    /*
    перед обработкой нового события завершить услуги время окончания которых наступило <= effectiveTime; 
        только потом обрабатывать новое событие
    */
    advanceServices(bank, effectiveTime);
    /* ----------------------------------------------------------------------------------------------------- */

    switch (event.type) {
        case EventType::StartOfBankDay:
            if (bank.pendingWorkPlaceReport) {
                throw std::runtime_error("Нельзя начать новый день до завершения статистики предыдущего дня");
            }

            // это фактическое начало дня
            bank.bankDayStart = DateTime{
                event.timestamp.date, 
                Time{8, 0}
            };
            bank.bankDayStarted = true;
            bank.bankDayEnded = false;

            // дневной счетчик начинается заново для каждого рабочего места банка
            for (std::size_t i = 0; i < bank.workPlaceStates.size(); ++i) {
                bank.workPlaceStates.get(i)->servedToday = 0;
            }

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

            // отказ посетителям которые еще ожидают обслуживания
            rejectWaitingAppeals(bank, bank.bankDayEnd);

            // начисление процентов по кредитам в пользу лицевого счета банка в валюте кредита
            chargeDailyCreditInterest(bank, bank.bankDayEnd);

            // начисление процентов по вкладам от текущего остатка
            payDailyRemainingInterest(bank, bank.bankDayEnd);

            // начисление процентов по вкладам от минимального остатка за день
            payDailyMinInterest(bank, bank.bankDayEnd);

            // если в 19:00 еще обслуживают посетителей то дождаться их завершения перед выводом
            bank.pendingWorkPlaceReport = bank.bankDayEnd.date;
            printPendingWorkPlaceReport(bank);

            // TODO: оставшиеся услуги обслуживаемых клиентов при переходе на другое место

            return;

        case EventType::EndOfBankMonth:
            // cначала все месячные кредиты, затем вклады на остаток и на минимум
            chargePeriodicCreditInterest(bank, event.timestamp, CreditType::Monthly, 12.0);
            payPeriodicDepositInterest(bank, event.timestamp, DepositType::MonthlyRemaining, 12.0, false);
            payPeriodicDepositInterest(bank, event.timestamp, DepositType::MonthlyMin, 12.0, true);

            return;

        case EventType::EndOfBankQuarter:
            // сначала квартальные кредиты, затем вклады на остаток и минимум
            chargePeriodicCreditInterest(bank, event.timestamp, CreditType::Quarterly, 4.0,
                OverdraftPolicy::Disallow);
            payPeriodicDepositInterest(bank, event.timestamp, DepositType::QuarterlyRemaining, 4.0, false);
            payPeriodicDepositInterest(bank, event.timestamp, DepositType::QuarterlyMin, 4.0, true);
            
            return;

        case EventType::EndOfBankSemiAnnual:
            // сначала полугодовые кредиты, затем вклады на остаток и минимум
            chargePeriodicCreditInterest(bank, event.timestamp, CreditType::SemiAnnually, 2.0,
                OverdraftPolicy::Allow);
            payPeriodicDepositInterest(bank, event.timestamp, DepositType::SemiAnnuallyRemaining, 2.0, false);
            payPeriodicDepositInterest(bank, event.timestamp, DepositType::SemiAnnuallyMin, 2.0, true);
            
            return;

        case EventType::EndOfBankAnnual:
            // сначала годовые кредиты, затем вклады на остаток и минимум
            chargePeriodicCreditInterest(bank, event.timestamp, CreditType::Annually, 1.0,
                OverdraftPolicy::Allow);
            payPeriodicDepositInterest(bank, event.timestamp, DepositType::AnnuallyRemaining, 1.0, false);
            payPeriodicDepositInterest(bank, event.timestamp, DepositType::AnnuallyMin, 1.0, true);

            // в отчете учитываются обслуживания, завершенные к времени события
            printWorkPlaceAnnualStats(bank.workPlaceStates, event.timestamp.date);
            for (std::size_t i = 0; i < bank.workPlaceStates.size(); ++i) {
                bank.workPlaceStates.get(i)->servedThisYear = 0;
            }
            return;

        case EventType::PersonalAppeal:
            if (event.timestamp.time.hour < 8 || event.timestamp.time.hour >= 19 || bank.bankDayEnded) {
                std::printf("%llu # %llu:%llu # Bank closed until 8:00\n", 
                    event.timestamp.date, event.timestamp.time.hour, event.timestamp.time.minute);
                return;
            }

            enqueuePersonalAppeal(bank, event);
            return;
    }

    throw std::invalid_argument("Неизвестный тип события");
}

void finishPendingServices(BankState& bank) {
    DateTime finishTime{};
    std::size_t index = 0;

    // пока есть незавершенные услуги
    while (nextServiceFinish(bank, finishTime, index)) {
        advanceServices(bank, finishTime);
    }
}
