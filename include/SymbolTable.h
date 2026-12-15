#pragma once

#include <string>
#include <vector>

class Decl;

// One symbol table for the whole program, organised as a stack of entries.
// Each entry records the scope level it was declared at.
class SymbolTable {
    public:
        void openScope();

        // discards every entry declared in the current scope
        void closeScope();

        void insert(const std::string& id, Decl* attr);

        // the innermost declaration of id, or nullptr
        Decl* retrieve(const std::string& id) const;

        // the declaration of id in the current scope only, or nullptr
        Decl* retrieveOneLevel(const std::string& id) const;

    private:
        struct IdEntry {
            std::string id;
            Decl* attr;
            int level;
        };

        std::vector<IdEntry> entries;
        int level = 1;
};
