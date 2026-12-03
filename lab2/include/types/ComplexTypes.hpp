#pragma once

#include <optional>

#include <types/BasicTypes.hpp>
#include <types/Enums.hpp>

struct Account {
    unsigned long long id; // Уникальный номер счета
    AccountType type; // Тип счета: debit; deposit; credit
    Money balance; // Объем средств на счете
    Currency currency; // Валюта счета: RUB; YUAN; USD; EUR
    std::optional<Money> dailyMinBalance = std::nullopt; // минимальный баланс с начала учета за день
    AccountOrigin origin = AccountOrigin::Unknown; // операция, которой открыт счет
    bool closed = false; // счет закрыт и больше не обслуживается
};

struct Deposit {
    unsigned long long id; // Уникальный номер вклада
    double annualRate; // Процентная ставка (пример: 6.32 = 6.32%)
    DepositType type; // Тип вклада
    Date creationDate; // Дата создания вклада
    unsigned long long termDays; // Полный срок вклада в днях
};

struct Credit {
    unsigned long long id; // Уникальный номер кредита
    double annualRate; // Процентная ставка (годовая) (пример: 6.32 = 6.32%)
    Money loanAmount; // Сумма займа
    CreditType type; // Тип кредита - периодичность начисления процентов
};

struct Client {
    unsigned long long id; // Индивидуальный номер клиента
    char name[100]; // Фамилия Имя Отчество / Название организации
    ClientType type; // Тип клиента
};

// заявка для последующего получения дебетовой карты
struct DebitCardApplication {
    unsigned long long clientId;
    Currency currency;
    DepositType depositType;
    DateTime submittedAt;
    bool issued = false; // по этой заявке карта уже выдана?
};

// заявка для последующего получения кредитной карты
struct CreditCardApplication {
    unsigned long long clientId;
    Currency currency;
    CreditType creditType;
    Money creditAmount;
    DateTime submittedAt;
    bool issued = false; // по этой заявке карта уже выдана?
};

struct ClientAccount {
    unsigned long long clientId; // Индивидуальный номер клиента
    unsigned long long accountId; // Уникальный номер счета
    unsigned long long depositId; // Уникальный номер вклада
};

struct BankAccount {
    unsigned long long accountId; // Уникальный номер счета банка
};

struct ClientCredit {
    unsigned long long clientId; // Индивидуальный номер клиента
    unsigned long long accountId; // Уникальный номер счета
    unsigned long long creditId; // Уникальный номер кредита
};

struct WorkPlace {
    WorkPlaceType type; // Тип рабочего места
    unsigned long long count; // Количество мест в филиале
};

struct ExchangeRate {
    Currency soldCurrency; // Продаваемая клиентом валюта
    Currency boughtCurrency; // Покупаемая клиентом валюта
    double rate; // Коэффициент обмена - отношение покупаемой валюты к продаваемой
};
