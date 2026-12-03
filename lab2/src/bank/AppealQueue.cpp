#include <utility>

#include <bank/AppealQueue.hpp>
#include <events/OperationType.hpp>

AppealQueue::AppealQueue() 
    : entries_(std::make_unique<Entry[]>(capacity)) {}

EnqueueAppealResult AppealQueue::enqueue(
    std::unique_ptr<PersonalAppealState>& appeal, 
    ClientType clientType) 
{
    if (size_ == capacity) {
        return EnqueueAppealResult::Full;
    }
    // клиентское обращение существует, имеет статус Waiting и содержит массив операций и их состояний
    if (!appeal || appeal->status != AppealStatus::Waiting || !appeal->appeal.operations || !appeal->operationStatuses) {
        return EnqueueAppealResult::InvalidAppeal;
    }

    /* --- ищет первую необработанную операцию (со статусом Pending) --- */ 
    unsigned long long operationIndex = 0;
    while (operationIndex < appeal->appeal.operationCount &&
        appeal->operationStatuses[operationIndex] != AppealOperationStatus::Pending) {
        ++operationIndex;
    }
    if (operationIndex == appeal->appeal.operationCount) {
        return EnqueueAppealResult::InvalidAppeal;
    }
    /* ------------------------------------------------------------------ */ 

    // проверка типа найденной необработанной операции
    const OperationType operationType = parseOperationType(appeal->appeal.operations[operationIndex].text);
    if (operationType != OperationType::BalanceInquiry &&
        operationType != OperationType::CreateAccount &&
        operationType != OperationType::CloseAccount &&
        operationType != OperationType::CurrencyExchange &&
        operationType != OperationType::TopUpFunds &&
        operationType != OperationType::WithdrawFunds &&
        operationType != OperationType::RequestDebitCard &&
        operationType != OperationType::GetDebitCard &&
        operationType != OperationType::RequestCreditCard &&
        operationType != OperationType::GetCreditCard) {
        return EnqueueAppealResult::UnsupportedOperation;
    }

    // см. таблицу стр. 16 - юр лицам услуга "Заявка на кредитную карту" не оказывается
    // получение кредитной карты для обычного юрлица также недоступно
    if ((operationType == OperationType::RequestCreditCard || 
        operationType == OperationType::GetCreditCard ||
        operationType == OperationType::CurrencyExchange) &&
        clientType == ClientType::LegalEntity) {
        return EnqueueAppealResult::UnsupportedClient;
    }

    // определить тип рабочего места по типу клиента
    WorkPlaceType requiredWorkPlace;
    switch (clientType) {
        case ClientType::IndividualClient:
        case ClientType::LegalEntity:
            requiredWorkPlace = WorkPlaceType::ClientManager;
            break;
        case ClientType::VipIndividualClient:
        case ClientType::VipLegalEntity:
            requiredWorkPlace = WorkPlaceType::VipClientManager;
            break;
        case ClientType::NotAClient:
            return EnqueueAppealResult::UnsupportedClient;
        default:
            return EnqueueAppealResult::UnsupportedClient;
    }
    // операция "Пополнение счёта" обслуживается в кассе (для всех типов клиентов)
    if (operationType == OperationType::TopUpFunds || operationType == OperationType::WithdrawFunds) {
        requiredWorkPlace = WorkPlaceType::CashDesk;
    }
    // операция "Обмен валюты" выполняется в обменном пункте
    if (operationType == OperationType::CurrencyExchange) {
        requiredWorkPlace = WorkPlaceType::CurrencyExchange;
    }

    // заполняю запись в очереди личных обращений
    const std::size_t tail = (head_ + size_) % capacity;
    entries_[tail].appeal = std::move(appeal);
    entries_[tail].requiredWorkPlace = requiredWorkPlace;
    entries_[tail].operationIndex = operationIndex;
    ++size_;

    return EnqueueAppealResult::Success;
}

WorkPlaceAssignment AppealQueue::assignNext(WorkPlaceState& workPlace) {
    // рабочее место не свободно
    if (workPlace.busy) {
        return {};
    }

    // обход очереди личных сообщений по size_
    for (std::size_t i = 0; i < size_; ++i) {
        const std::size_t entryIndex = (head_ + i) % capacity;
        // сравнение типа рабочего места нужного обращению и данному аргументом
        if (entries_[entryIndex].requiredWorkPlace != workPlace.type) {
            continue;
        }

        // найдено первое подходящее ожидающее обращение
        /*
        связываем:
            конкретное рабочее место
            личное обращение, которое ему назначили
            индекс операции для выполнения
        */
        WorkPlaceAssignment assignment;
        assignment.workPlace = &workPlace;
        assignment.appeal = std::move(entries_[entryIndex].appeal);
        assignment.operationIndex = entries_[entryIndex].operationIndex;

        // остальные записи массива сдвигаются чтобы убрать из очереди назначенного посетителя
        for (std::size_t j = i + 1; j < size_; ++j) {
            entries_[(head_ + j - 1) % capacity] = std::move(entries_[(head_ + j) % capacity]);
        }
        --size_;

        workPlace.busy = true;
        assignment.appeal->status = AppealStatus::InService; // этап обращения
        assignment.appeal->operationStatuses[assignment.operationIndex] = AppealOperationStatus::InProgress; // состояние операции

        return assignment;
    }

    return {};
}

std::unique_ptr<PersonalAppealState> AppealQueue::takeNext() {
    if (size_ == 0) return nullptr;

    std::unique_ptr<PersonalAppealState> appeal = std::move(entries_[head_].appeal);
    head_ = (head_ + 1) % capacity;
    --size_;

    return appeal;
}

std::size_t AppealQueue::size() const {
    return size_;
}
