#include "SymbolTable.h"

void SymbolTable::openScope() {
    level++;
}

void SymbolTable::closeScope() {
    while (!entries.empty() && entries.back().level == level) {
        entries.pop_back();
    }
    level--;
}

void SymbolTable::insert(const std::string& id, Decl* attr) {
    entries.push_back({id, attr, level});
}

Decl* SymbolTable::retrieve(const std::string& id) const {
    for (auto it = entries.rbegin(); it != entries.rend(); ++it) {
        if (it->id == id) {
            return it->attr;
        }
    }
    return nullptr;
}

Decl* SymbolTable::retrieveOneLevel(const std::string& id) const {
    for (auto it = entries.rbegin(); it != entries.rend() && it->level == level; ++it) {
        if (it->id == id) {
            return it->attr;
        }
    }
    return nullptr;
}
