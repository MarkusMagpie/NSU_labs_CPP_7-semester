#pragma once

#include <memory>
#include <utility>

#include <events/Event.hpp>

// состояние операциий в ходе обслуживания
enum class AppealOperationStatus {
    Pending,
    InProgress,
    Completed,
    Rejected
};

// статусы обслуживания обращения посетителя
enum class AppealStatus {
    Waiting,
    InService,
    Finished
};

// данные личного обращения и его состояние при обработке
struct PersonalAppealState {
    DateTime arrivalTime; // дата и время обращения посетителя из входного события
    PersonalAppealInput appeal; // посетитель и массив запрошенных им операций
    std::unique_ptr<AppealOperationStatus[]> operationStatuses; // состояние каждой запрошенной польлзователем операции
    AppealStatus status; // этап обращения

    PersonalAppealState(DateTime arrival, PersonalAppealInput&& personalAppeal)
        : arrivalTime(arrival),
          appeal(std::move(personalAppeal)),
          operationStatuses(appeal.operationCount == 0 ? nullptr :
              std::make_unique<AppealOperationStatus[]>(appeal.operationCount)),
          status(appeal.operationCount == 0 ? AppealStatus::Finished : AppealStatus::Waiting)
    {
    }
};
