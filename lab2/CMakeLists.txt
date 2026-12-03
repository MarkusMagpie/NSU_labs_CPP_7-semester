cmake_minimum_required(VERSION 3.14)
project(lab2 CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(WITH_TESTS "Build unit tests (downloads Catch2 if not present)" OFF)

message(STATUS "source directory: ${CMAKE_SOURCE_DIR}")
message(STATUS "WITH_TESTS: ${WITH_TESTS}")

add_library(bank_core STATIC
    src/types/BankRounding.cpp
    src/types/DateTime.cpp
    src/types/Money.cpp
    src/tables/AccountTable.cpp
    src/tables/DepositTable.cpp
    src/tables/CreditTable.cpp
    src/tables/ClientTable.cpp
    src/io/InputReader.cpp
    src/events/EventProcessor.cpp
    src/events/OperationType.cpp
    src/bank/BankLookup.cpp
    src/bank/WorkPlaceState.cpp
    src/bank/AppealQueue.cpp
    src/bank/BalanceInquiry.cpp
    src/bank/AccountOpening.cpp
    src/bank/AccountClosure.cpp
    src/bank/AccountTopUp.cpp
    src/bank/AccountWithdrawal.cpp
    src/bank/CurrencyExchange.cpp
    src/bank/LoanIssue.cpp
    src/bank/TermDeposit.cpp
    src/bank/DebitCardApplication.cpp
    src/bank/CreditCardApplication.cpp
    src/bank/DebitCardIssue.cpp
    src/bank/CreditCardIssue.cpp
    src/bank/DailyCreditInterest.cpp
    src/bank/DailyDepositInterest.cpp
    src/bank/PeriodicInterest.cpp
    src/bank/Interest.cpp
    src/bank/Transfer.cpp
    src/bank/OrderBook.cpp
    src/types/Enums.cpp
)

target_include_directories(bank_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# консольное приложение моделирования банка
add_executable(bank src/main.cpp)
target_link_libraries(bank PRIVATE bank_core)

if(WITH_TESTS)
    # cmake переменная WITH_TESTS превращается в shell переменную
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env WITH_TESTS=1
                ${CMAKE_SOURCE_DIR}/get_dependencies.sh
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        RESULT_VARIABLE RESULT
    )

    if(NOT RESULT EQUAL 0)
        message(FATAL_ERROR "get_dependencies.sh failed")
    endif()

    enable_testing()
    add_subdirectory(tests)
endif()
