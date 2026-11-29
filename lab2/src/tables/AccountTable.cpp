#include <tables/AccountTable.hpp>

bool AccountTable::add(const Account& new_account) {
    return accounts_.add(new_account);
}

Account* AccountTable::findById(unsigned long long id) {
    for (std::size_t i = 0; i < accounts_.size(); ++i) {
        Account* account = accounts_.get(i);
        if (account->id == id) {
            return account;
        }
    }

    return nullptr;
}

const Account* AccountTable::findById(unsigned long long id) const {
    for (std::size_t i = 0; i < accounts_.size(); ++i) {
        const Account* account = accounts_.get(i);
        if (account->id == id) {
            return account;
        }
    }
    
    return nullptr;
}

Account* AccountTable::get(std::size_t index) {
    return accounts_.get(index);
}

const Account* AccountTable::get(std::size_t index) const {
    return accounts_.get(index);
}

std::size_t AccountTable::size() const {
    return accounts_.size();
}
