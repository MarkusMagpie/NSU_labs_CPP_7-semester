#include <cstdio>

#include <bank/OrderBook.hpp>

namespace {
// сумма должна быть неотрицательной и содержать от 0 до 999 тысячных
bool validAmount(const MoneyParts& amount) {
    return !amount.negative && amount.thousandths < 1000;
}

} // namespace

bool OrderBook::logTransfer(DateTime timestamp, unsigned long long fromId, unsigned long long toId, const MoneyParts& amount) {
    if (!validAmount(amount)) return false;
    
    return std::fprintf(stderr, "%llu # %llu:%llu # %llu -> %llu # %llu.%03llu\n", 
        timestamp.date, timestamp.time.hour, timestamp.time.minute, 
        fromId, 
        toId, 
        amount.whole, amount.thousandths) >= 0;
}

bool OrderBook::logDeposit(DateTime timestamp, unsigned long long accountId, const MoneyParts& amount) {
    if (!validAmount(amount)) return false;

    return std::fprintf(stderr, "%llu # %llu:%llu # -> %llu # %llu.%03llu\n", 
        timestamp.date, timestamp.time.hour, timestamp.time.minute,
        accountId, 
        amount.whole, amount.thousandths) >= 0;
}

bool OrderBook::logWithdrawal(DateTime timestamp, unsigned long long accountId, const MoneyParts& amount) {
    if (!validAmount(amount)) return false;

    return std::fprintf(stderr, "%llu # %llu:%llu # %llu -> # %llu.%03llu\n",
        timestamp.date, timestamp.time.hour, timestamp.time.minute,
        accountId, 
        amount.whole, amount.thousandths) >= 0;
}
