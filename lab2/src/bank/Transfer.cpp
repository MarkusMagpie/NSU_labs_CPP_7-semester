#include <limits>
#include <stdexcept>

#include <types/DateTime.hpp>
#include <types/Money.hpp>
#include <bank/Transfer.hpp>
#include <bank/OrderBook.hpp>

namespace {
// сравнение модулей сумм: |left| < |right| -> -1; |left| > |right| -> 1
int compareMagnitude(const MoneyParts& left, const MoneyParts& right) {
    if (left.whole != right.whole) {
        return left.whole < right.whole ? -1 : 1;
    }
    if (left.thousandths != right.thousandths) {
        return left.thousandths < right.thousandths ? -1 : 1;
    }
    
    return 0;
}

// складывает денежные суммы по частям
MoneyParts addParts(const MoneyParts& left, const MoneyParts& right) {
    MoneyParts result{};
    if (left.negative == right.negative) {
        // знаки одинаковые -> складываю модули
        result.thousandths = left.thousandths + right.thousandths;
        const unsigned long long carry = result.thousandths / 1000;
        result.thousandths %= 1000;
        
        const auto max = std::numeric_limits<unsigned long long>::max();
        if (left.whole > max - right.whole || left.whole + right.whole > max - carry) {
            throw std::overflow_error("Переполнение денежной суммы");
        }

        result.whole = left.whole + right.whole + carry;
        result.negative = left.negative;
    } else {
        // знаки разные -> вычитаю меньший модуль из большего
        const int comparison = compareMagnitude(left, right); // у кого больше модуль?
        const MoneyParts& larger = comparison >= 0 ? left : right;
        const MoneyParts& smaller = comparison >= 0 ? right : left;

        result.whole = larger.whole - smaller.whole;
        
        if (larger.thousandths < smaller.thousandths) {
            --result.whole;
            result.thousandths = larger.thousandths + 1000 - smaller.thousandths;
        } else {
            result.thousandths = larger.thousandths - smaller.thousandths;
        }

        // знак беру у числа с большим модулем
        result.negative = larger.negative && (result.whole != 0 || result.thousandths != 0);
    }

    return result;
}

Money fromParts(const MoneyParts& parts) {
    return moneyFromParts(parts.whole, parts.thousandths, parts.negative);
}
} // namespace



TransferResult transfer(Account& from, Account& to, Money amount, DateTime timestamp, 
    OverdraftPolicy overdraft) 
{
    if (&from == &to || from.id == to.id) return TransferResult::SameAccount;
    if (from.currency != to.currency) return TransferResult::DifferentCurrencies;
    if (!isValidTime(timestamp.time)) return TransferResult::InvalidTime;

    // сумма перевода amount в MoneyParts
    MoneyParts amountParts{};
    try {
        amountParts = moneyToParts(amount);
    } catch (const std::invalid_argument&) {
        return TransferResult::InvalidAmount;
    } catch (const std::overflow_error&) {
        return TransferResult::InvalidAmount;
    }
    // сумма денег которую запрашивает счет у другого строго положительна
    if (amountParts.negative || (amountParts.whole == 0 && amountParts.thousandths == 0)) {
        return TransferResult::InvalidAmount;
    }

    /* проверка обоих балансов (объемов средств на счете) */
    MoneyParts fromPartsValue{};
    MoneyParts toPartsValue{};
    try {
        fromPartsValue = moneyToParts(from.balance);
        toPartsValue = moneyToParts(to.balance);
    } catch (const std::invalid_argument&) {
        return TransferResult::InvalidBalance;
    } catch (const std::overflow_error&) {
        return TransferResult::InvalidBalance;
    }
    /* -------------------------------------------------- */

    // по умолчанию у отправителя должно хватать денег -> если OverdraftPolicy::Disallow && если баланс меньше amount -> InsufficientFunds
    if (overdraft == OverdraftPolicy::Disallow &&
        (fromPartsValue.negative || compareMagnitude(fromPartsValue, amountParts) < 0)) {
        return TransferResult::InsufficientFunds;
    }

    // вычисление новых/обновленных балансов
    Money newFromBalance;
    Money newToBalance;
    try {
        // баланс отправителя
        MoneyParts negativeAmount = amountParts;
        negativeAmount.negative = true;
        newFromBalance = fromParts(addParts(fromPartsValue, negativeAmount));

        // баланс получателя
        newToBalance = fromParts(addParts(toPartsValue, amountParts));
    } catch (const std::invalid_argument&) {
        return TransferResult::AmountOutOfRange;
    } catch (const std::overflow_error&) {
        return TransferResult::AmountOutOfRange;
    }

    /* --- ЛОГ ТРАНЗАКЦИЙ --- */
    // запись в stderr как требует ТЗ для журнала транзакций
    // например: 5 # 19:0 # 101 -> 201 # 2.350
    if (!OrderBook::logTransfer(timestamp, from.id, to.id, amountParts)) {
        return TransferResult::LogError;
    }
    /* ---------------------- */

    from.balance = newFromBalance;
    to.balance = newToBalance;

    /* -------------------------------------------------------------------- */
    // если учет минимума включен то сохраняю наименьший баланс за день
    if (from.dailyMinBalance && from.balance < *from.dailyMinBalance) {
        from.dailyMinBalance = from.balance;
    }
    if (to.dailyMinBalance && to.balance < *to.dailyMinBalance) {
        to.dailyMinBalance = to.balance;
    }
    /* -------------------------------------------------------------------- */

    return TransferResult::Success;
}

TransferResult settleAccountClosure(Account& account, Account& bankAccount,
    Money fee, DateTime timestamp, Money& payout)
{
    if (&account == &bankAccount || account.id == bankAccount.id) return TransferResult::SameAccount;
    if (account.currency != bankAccount.currency) return TransferResult::DifferentCurrencies;
    if (!isValidTime(timestamp.time)) return TransferResult::InvalidTime;

    MoneyParts feeParts{};
    MoneyParts payoutParts{};
    Money newBankBalance;
    Money payoutAmount; // сумма к выдаче закрывающему счет клиенту
    try {
        feeParts = moneyToParts(fee);
        const MoneyParts balanceParts = moneyToParts(account.balance);
        const MoneyParts bankBalanceParts = moneyToParts(bankAccount.balance);
        if (feeParts.negative) return TransferResult::InvalidAmount;
        if (balanceParts.negative || 
            compareMagnitude(balanceParts, feeParts) < 0) {
            return TransferResult::InsufficientFunds;
        }

        MoneyParts negativeFee = feeParts;
        negativeFee.negative = true;
        payoutParts = addParts(balanceParts, negativeFee); // баланс клиента - тариф
        payoutAmount = fromParts(payoutParts);
        newBankBalance = fromParts(addParts(bankBalanceParts, feeParts)); // баланс лицевого счета банка + тариф
    } catch (const std::invalid_argument&) {
        return TransferResult::AmountOutOfRange;
    } catch (const std::overflow_error&) {
        return TransferResult::AmountOutOfRange;
    }

    // логирование
    if ((feeParts.whole != 0 || feeParts.thousandths != 0) &&
        !OrderBook::logTransfer(timestamp, account.id, bankAccount.id, feeParts)) return TransferResult::LogError;
    if ((payoutParts.whole != 0 || payoutParts.thousandths != 0) &&
        !OrderBook::logWithdrawal(timestamp, account.id, payoutParts)) return TransferResult::LogError;

    account.balance = 0.0; // при закрытии все деньги выдаются на руки
    bankAccount.balance = newBankBalance;
    
    if (account.dailyMinBalance && account.balance < *account.dailyMinBalance) {
        account.dailyMinBalance = account.balance;
    }
    if (bankAccount.dailyMinBalance && bankAccount.balance < *bankAccount.dailyMinBalance) {
        bankAccount.dailyMinBalance = bankAccount.balance;
    }

    payout = payoutAmount;
    
    return TransferResult::Success;
}

TransferResult depositCash(Account& account, Money amount, DateTime timestamp) {
    if (!isValidTime(timestamp.time)) return TransferResult::InvalidTime;

    MoneyParts amountParts{};
    Money newBalance;
    try {
        amountParts = moneyToParts(amount);
        if (amountParts.negative || (amountParts.whole == 0 && amountParts.thousandths == 0)) {
            return TransferResult::InvalidAmount;
        }

        newBalance = fromParts(addParts(moneyToParts(account.balance), amountParts));
    } catch (const std::invalid_argument&) {
        return TransferResult::AmountOutOfRange;
    } catch (const std::overflow_error&) {
        return TransferResult::AmountOutOfRange;
    }

    /* --- ЛОГ ПОПОЛНЕНИЯ СЧЕТА --- */
    // пример: "1 # 10:5 # -> 101 # 100.000"
    if (!OrderBook::logDeposit(timestamp, account.id, amountParts)) {
        return TransferResult::LogError;
    }
    /* ---------------------------- */

    account.balance = newBalance;
    if (account.dailyMinBalance && account.balance < *account.dailyMinBalance) {
        account.dailyMinBalance = account.balance;
    }
    
    return TransferResult::Success;
}

TransferResult withdrawCash(Account& account, Money amount, DateTime timestamp) {
    if (!isValidTime(timestamp.time)) return TransferResult::InvalidTime;
    
    MoneyParts amountParts{};
    Money newBalance;

    try {
        amountParts = moneyToParts(amount);
        if (amountParts.negative || (amountParts.whole == 0 && amountParts.thousandths == 0)) {
            return TransferResult::InvalidAmount;
        }
        const MoneyParts balanceParts = moneyToParts(account.balance);
        if (balanceParts.negative || compareMagnitude(balanceParts, amountParts) < 0) {
            return TransferResult::InsufficientFunds;
        }
        MoneyParts negativeAmount = amountParts;
        negativeAmount.negative = true;
        newBalance = fromParts(addParts(balanceParts, negativeAmount));
    } catch (const std::invalid_argument&) {
        return TransferResult::AmountOutOfRange;
    } catch (const std::overflow_error&) {
        return TransferResult::AmountOutOfRange;
    }

    if (!OrderBook::logWithdrawal(timestamp, account.id, amountParts)) return TransferResult::LogError;
    
    account.balance = newBalance;
    
    if (account.dailyMinBalance && account.balance < *account.dailyMinBalance) {
        account.dailyMinBalance = account.balance;
    }

    return TransferResult::Success;
}

TransferResult issueLoanCash(Account& bankAccount, Money amount, Money fee, DateTime timestamp) {
    if (!isValidTime(timestamp.time)) return TransferResult::InvalidTime;
    MoneyParts amountParts{};
    MoneyParts feeParts{};
    Money newBalance;
    Money afterWithdrawal;
    try {
        amountParts = moneyToParts(amount);
        feeParts = moneyToParts(fee);
        if (amountParts.negative || 
            (amountParts.whole == 0 && amountParts.thousandths == 0) ||
            feeParts.negative) return TransferResult::InvalidAmount;
        
        const MoneyParts bankBalance = moneyToParts(bankAccount.balance);
        if (bankBalance.negative || 
            compareMagnitude(bankBalance, amountParts) < 0) {
            return TransferResult::InsufficientFunds;
        }

        MoneyParts negativeAmount = amountParts;
        negativeAmount.negative = true;
        afterWithdrawal = fromParts(addParts(bankBalance, negativeAmount)); // счет банка - вся сумма займа
        newBalance = fromParts(addParts(moneyToParts(afterWithdrawal), feeParts)); // счет банка + тариф за займ
    } catch (const std::invalid_argument&) {
        return TransferResult::AmountOutOfRange;
    } catch (const std::overflow_error&) {
        return TransferResult::AmountOutOfRange;
    }

    // вся сумма выдается клиенту; тариф он вносит отдельно наличными
    if (!OrderBook::logWithdrawal(timestamp, bankAccount.id, amountParts)) return TransferResult::LogError;
    if ((feeParts.whole != 0 || feeParts.thousandths != 0) &&
        !OrderBook::logDeposit(timestamp, bankAccount.id, feeParts)) return TransferResult::LogError;

    bankAccount.balance = newBalance;

    if (bankAccount.dailyMinBalance && afterWithdrawal < *bankAccount.dailyMinBalance) {
        bankAccount.dailyMinBalance = afterWithdrawal;
    }
    
    return TransferResult::Success;
}

TransferResult exchangeCash(Account& soldAccount, Account& boughtAccount,
    Money soldAmount, 
    Money boughtAmount, 
    DateTime timestamp)
{
    if (&soldAccount == &boughtAccount || soldAccount.id == boughtAccount.id) return TransferResult::SameAccount;
    if (!isValidTime(timestamp.time)) return TransferResult::InvalidTime;

    MoneyParts soldParts{};
    MoneyParts boughtParts{};
    Money newSoldBalance;
    Money newBoughtBalance;
    try {
        soldParts = moneyToParts(soldAmount);
        boughtParts = moneyToParts(boughtAmount);
        if (soldParts.negative || (soldParts.whole == 0 && soldParts.thousandths == 0) ||
            boughtParts.negative || (boughtParts.whole == 0 && boughtParts.thousandths == 0)) {
            return TransferResult::InvalidAmount;
        }
        
        const MoneyParts soldBalance = moneyToParts(soldAccount.balance);
        const MoneyParts boughtBalance = moneyToParts(boughtAccount.balance);
        if (boughtBalance.negative || compareMagnitude(boughtBalance, boughtParts) < 0) {
            return TransferResult::InsufficientFunds;
        }

        MoneyParts negativeBought = boughtParts;
        negativeBought.negative = true;
        newSoldBalance = fromParts(addParts(soldBalance, soldParts));
        newBoughtBalance = fromParts(addParts(boughtBalance, negativeBought));
    } catch (const std::invalid_argument&) {
        return TransferResult::AmountOutOfRange;
    } catch (const std::overflow_error&) {
        return TransferResult::AmountOutOfRange;
    }

    // лог зачисления наличных клиента и выдачи наличных в другой валюте
    if (!OrderBook::logDeposit(timestamp, soldAccount.id, soldParts)) return TransferResult::LogError;
    if (!OrderBook::logWithdrawal(timestamp, boughtAccount.id, boughtParts)) return TransferResult::LogError;

    soldAccount.balance = newSoldBalance;
    boughtAccount.balance = newBoughtBalance;

    if (soldAccount.dailyMinBalance && soldAccount.balance < *soldAccount.dailyMinBalance) {
        soldAccount.dailyMinBalance = soldAccount.balance;
    }
    if (boughtAccount.dailyMinBalance && boughtAccount.balance < *boughtAccount.dailyMinBalance) {
        boughtAccount.dailyMinBalance = boughtAccount.balance;
    }

    return TransferResult::Success;
}

TransferResult withdrawCashWithFee(Account& account, Account& bankAccount,
    Money amount, Money fee, DateTime timestamp)
{
    if (&account == &bankAccount || account.id == bankAccount.id) return TransferResult::SameAccount;
    if (account.currency != bankAccount.currency) return TransferResult::DifferentCurrencies;
    if (!isValidTime(timestamp.time)) return TransferResult::InvalidTime;

    MoneyParts amountParts{};
    MoneyParts feeParts{};
    Money newAccountBalance;
    Money newBankBalance;
    Money afterWithdrawal;
    try {
        amountParts = moneyToParts(amount);
        feeParts = moneyToParts(fee);
        if (amountParts.negative || 
            (amountParts.whole == 0 && amountParts.thousandths == 0) ||
            feeParts.negative || 
            (feeParts.whole == 0 && feeParts.thousandths == 0)) {
            return TransferResult::InvalidAmount;
        }

        const MoneyParts balanceParts = moneyToParts(account.balance);
        const MoneyParts bankBalanceParts = moneyToParts(bankAccount.balance);
        
        // проверка достаточности средств
        const MoneyParts totalParts = addParts(amountParts, feeParts); // сумма снятия + тариф
        if (balanceParts.negative || compareMagnitude(balanceParts, totalParts) < 0) {
            return TransferResult::InsufficientFunds;
        }

        MoneyParts negativeAmount = amountParts;
        negativeAmount.negative = true;
        MoneyParts negativeFee = feeParts;
        negativeFee.negative = true;
        afterWithdrawal = fromParts(addParts(balanceParts, negativeAmount)); // баланс клиента после снятия суммы снятия
        newAccountBalance = fromParts(addParts(moneyToParts(afterWithdrawal), negativeFee)); // баланс клиента после снятия тарифа
        newBankBalance = fromParts(addParts(bankBalanceParts, feeParts)); // балансу банка добавляется тариф
    } catch (const std::invalid_argument&) {
        return TransferResult::AmountOutOfRange;
    } catch (const std::overflow_error&) {
        return TransferResult::AmountOutOfRange;
    }

    if (!OrderBook::logWithdrawal(timestamp, account.id, amountParts)) return TransferResult::LogError;
    if (!OrderBook::logTransfer(timestamp, account.id, bankAccount.id, feeParts)) return TransferResult::LogError;

    // обновление баланса клиента и лицевого счета банка
    account.balance = newAccountBalance;
    bankAccount.balance = newBankBalance;
    if (account.dailyMinBalance && account.balance < *account.dailyMinBalance) {
        account.dailyMinBalance = account.balance;
    }
    if (bankAccount.dailyMinBalance && bankAccount.balance < *bankAccount.dailyMinBalance) {
        bankAccount.dailyMinBalance = bankAccount.balance;
    }
    return TransferResult::Success;
}
