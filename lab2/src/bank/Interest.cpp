#include <cmath>
#include <stdexcept>

#include <types/BankRounding.hpp>
#include <bank/Interest.hpp>
#include <types/Money.hpp>

// округление до тысячных
// пример: interest = 12.3456789 -> 12.346
Money roundInterest(double interest) {
    double thousandths = bankRound(interest * 1000.0); // 12.3456789 -> 12346
    // 2^53 = 9007199254740992
    if (!std::isfinite(thousandths) ||
        thousandths < 0.0 ||
        thousandths > 9007199254740992.0) {
        throw std::overflow_error("Сумма процентов выходит за допустимый диапазон");
    }
    // тысячные -> целое число
    auto units = static_cast<unsigned long long>(thousandths);

    return moneyFromParts(units / 1000, units % 1000);
}
