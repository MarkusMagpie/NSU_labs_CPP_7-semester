#include <cstdio>
#include <cstdlib>
#include <exception>

#include <bank/BankState.hpp>
#include <bank/DailyDepositInterest.hpp>
#include <bank/PeriodicInterest.hpp>
#include <events/EventProcessor.hpp>
#include <io/InputReader.hpp>

int main() {
    try {
        /* --- Чтение всех начальных таблиц из stdin --- */
        BankState bank;
        readAccounts(bank.accounts);

        readDeposits(bank.deposits);

        readCredits(bank.credits);

        readClients(bank.clients);

        readClientAccounts(bank.clientAccounts);

        readBankAccounts(bank.bankAccounts);

        readClientCredits(bank.clientCredits);

        readWorkPlaces(bank.workPlaces);
        initializeWorkPlaceStates(bank.workPlaces, bank.workPlaceStates);

        readExchangeRates(bank.exchangeRates);
        /* --------------------------------------------- */

        Event event{};
        while (readEvent(event)) {
            processEvent(bank, event);
        }
        
        finishPendingServices(bank);
    } catch (const BankDefault&) {
        std::printf("Bank defaulted\n");
        return EXIT_FAILURE;
    } catch (const ClientDefault&) {
        std::printf("Client defaulted\n");
        return EXIT_FAILURE;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Ошибка чтения: %s\n", error.what());
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
