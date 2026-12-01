#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <unistd.h>

#include <bank/BankState.hpp>
#include <events/EventProcessor.hpp>
#include <types/BankRounding.hpp>

// подключение Catch2 и CTest
TEST_CASE("Catch2 работает") {
    REQUIRE(2 + 2 == 4);
}

/* ----- Банковское округление -----*/
TEST_CASE("Округление до ближайшего целого") {
    REQUIRE(bankRound(0.0) == 0.0);
    REQUIRE(bankRound(2.25) == 2.0);
    REQUIRE(bankRound(2.75) == 3.0);
    REQUIRE(bankRound(-2.25) == -2.0);
    REQUIRE(bankRound(-2.75) == -3.0);
}

TEST_CASE("Половина округляется к четному целому") {
    REQUIRE(bankRound(0.5) == 0.0);
    REQUIRE(bankRound(1.5) == 2.0);
    REQUIRE(bankRound(2.5) == 2.0);
    REQUIRE(bankRound(3.5) == 4.0);
    REQUIRE(bankRound(-2.5) == -2.0);
    REQUIRE(bankRound(-3.5) == -4.0);
}
/* ---------------------------------*/

namespace {
// перехват вывода программы 
class ScopedStdout {
private:
    int saved_;
public:
    explicit ScopedStdout(std::FILE* output) : saved_(-1) {
        if (std::fflush(stdout) != 0) {
            throw std::runtime_error("Не удалось очистить stdout");
        }
        saved_ = dup(STDOUT_FILENO);
        if (saved_ == -1) {
            throw std::runtime_error("Не удалось сохранить stdout");
        }
        if (dup2(fileno(output), STDOUT_FILENO) == -1) {
            close(saved_);
            throw std::runtime_error("Не удалось перенаправить stdout");
        }
    }

    ~ScopedStdout() {
        std::fflush(stdout);
        dup2(saved_, STDOUT_FILENO);
        close(saved_);
    }

    ScopedStdout(const ScopedStdout&) = delete;
    ScopedStdout& operator=(const ScopedStdout&) = delete;
};

// создать тестовое обращение с услугой Balance Inquiry
Event makeBalanceAppeal(const char* name, unsigned long long accountId, 
    unsigned long long hour, unsigned long long minute) 
{
    // создание события типа PersonalAppeal
    Event event{};
    event.type = EventType::PersonalAppeal;
    event.timestamp = DateTime{1, Time{hour, minute}};
    // заполнение имени и типа клиента события
    std::snprintf(event.personalAppeal.name, sizeof(event.personalAppeal.name), "%s", name);
    std::snprintf(event.personalAppeal.clientKind, sizeof(event.personalAppeal.clientKind), "Individual");
    // создание одной операции
    event.personalAppeal.operationCount = 1;
    event.personalAppeal.operations = std::make_unique<AppealOperation[]>(1);
    // запись в операцию строки
    std::snprintf(event.personalAppeal.operations[0].text, 
        sizeof(event.personalAppeal.operations[0].text), "Balance Inquiry # %llu", accountId);

    return event;
}

// прочитать сохраненный вывод из временного файла и вывести строкой
std::string readOutput(std::FILE* file) {
    if (std::fseek(file, 0, SEEK_SET) != 0) {
        throw std::runtime_error("Не удалось прочитать вывод");
    }
    // чтение файла кусками и добавление в result
    std::string result;
    char buffer[256];
    std::size_t count = 0;
    while ((count = std::fread(buffer, 1, sizeof(buffer), file)) != 0) {
        result.append(buffer, count);
    }

    if (std::ferror(file)) {
        throw std::runtime_error("Ошибка чтения вывода");
    }

    return result;
}
} // namespace

TEST_CASE("Один клиент обслуживается на подходящем ему рабочем месте") {
    BankState bank;
    // добавить клиента, ее счет, связать их таблицей, одно окно обращений
    REQUIRE(bank.clients.add(Client{1, "Alice", ClientType::IndividualClient}));
    REQUIRE(bank.accounts.add(Account{101, AccountType::Deposit, 1000.000, Currency::RUB}));
    REQUIRE(bank.clientAccounts.add(ClientAccount{1, 101, 301}));
    REQUIRE(bank.workPlaces.add(WorkPlace{WorkPlaceType::ClientManager, 1}));
    initializeWorkPlaceStates(bank.workPlaces, bank.workPlaceStates);

    // начало дня в банке
    Event start{};
    start.type = EventType::StartOfBankDay;
    start.timestamp = DateTime{1, Time{8, 0}};
    processEvent(bank, start);

    // временный файл для вывода
    const auto closeFile = [](std::FILE* file) { 
        std::fclose(file); // лямбда сработает при выходе output из области видимости 
    };
    const std::unique_ptr<std::FILE, decltype(closeFile)> output(std::tmpfile(), closeFile);
    REQUIRE(output != nullptr);

    bool assigned = false;
    long beforeCompletion = -1;
    {
        // все что программа выведет в stdout внутри этого блока попадет во временный файл
        ScopedStdout redirect(output.get());
        // передача в бан обращения и его обработка
        Event appeal = makeBalanceAppeal("Alice", 101, 10, 0);
        processEvent(bank, appeal);

        const WorkPlaceAssignment& active = bank.activeAssignments[0];
        assigned = bank.workPlaceStates.get(0)->busy && // место занято
            active.appeal && // на нем активное обращение 
            active.startTime.time.hour == 10 && 
            active.startTime.time.minute == 0 &&
            active.finishTime.time.hour == 10 && 
            active.finishTime.time.minute == 5 &&
            bank.appealQueue.size() == 0; // в очереди никого нет тк Alice уже заняла место

        std::fflush(stdout);

        // продвигает обслуживание до завершения ожидающих назначенных услуг - до 10:05
        finishPendingServices(bank);
    }

    CHECK(assigned);
    CHECK_FALSE(bank.workPlaceStates.get(0)->busy);
    CHECK_FALSE(bank.activeAssignments[0].appeal);
    CHECK(bank.appealQueue.size() == 0);
    CHECK(readOutput(output.get()) == "1 # 10:5 # Balance of 101 # 1000.000\n");
}

TEST_CASE("Второй клиент ждет пока обслуживание первого более раннего клиента завершится") {
    BankState bank;
    REQUIRE(bank.clients.add(Client{1, "Alice", ClientType::IndividualClient}));
    REQUIRE(bank.clients.add(Client{2, "Bob", ClientType::IndividualClient}));
    REQUIRE(bank.accounts.add(Account{101, AccountType::Deposit, 1000.000, Currency::RUB}));
    REQUIRE(bank.accounts.add(Account{102, AccountType::Deposit, 2000.000, Currency::RUB}));
    REQUIRE(bank.clientAccounts.add(ClientAccount{1, 101, 301}));
    REQUIRE(bank.clientAccounts.add(ClientAccount{2, 102, 302}));
    REQUIRE(bank.workPlaces.add(WorkPlace{WorkPlaceType::ClientManager, 1}));
    initializeWorkPlaceStates(bank.workPlaces, bank.workPlaceStates);

    Event start{};
    start.type = EventType::StartOfBankDay;
    start.timestamp = DateTime{1, Time{8, 0}};
    processEvent(bank, start);

    const auto closeFile = [](std::FILE* file) { std::fclose(file); };
    const std::unique_ptr<std::FILE, decltype(closeFile)> output(std::tmpfile(), closeFile);
    REQUIRE(output != nullptr);
    bool secondWaiting = false;
    long beforeCompletion = -1;
    {
        ScopedStdout redirect(output.get());
        // Alice приходит в 10:00
        Event first = makeBalanceAppeal("Alice", 101, 10, 0);
        processEvent(bank, first);
        // Bob приходит в 10:01
        Event second = makeBalanceAppeal("Bob", 102, 10, 1);
        processEvent(bank, second);

        const WorkPlaceAssignment& active = bank.activeAssignments[0];
        secondWaiting = bank.workPlaceStates.get(0)->busy && // место занято
            bank.appealQueue.size() == 1 && // в очереди обращений одно обращение
            active.appeal && 
            std::string(active.appeal->appeal.name) == "Alice" && // на рабочем месте Alice
            active.finishTime.time.hour == 10 && 
            active.finishTime.time.minute == 5; // ее операция закончится в 10:05

        std::fflush(stdout);

        finishPendingServices(bank);
    }

    CHECK(secondWaiting);
    CHECK_FALSE(bank.workPlaceStates.get(0)->busy);
    CHECK_FALSE(bank.activeAssignments[0].appeal);
    CHECK(bank.appealQueue.size() == 0);
    CHECK(readOutput(output.get()) ==
        "1 # 10:5 # Balance of 101 # 1000.000\n" 
        "1 # 10:10 # Balance of 102 # 2000.000\n");
}
