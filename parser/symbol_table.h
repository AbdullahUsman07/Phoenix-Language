
#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <iomanip>
#include <iostream>

enum class TypeKind
{
    INTEGER,
    FLOAT,
    BOOL,
    STRING,
    NOTHING,
    LIST,
    ERROR
};

struct PhoenixType
{
    TypeKind kind = TypeKind::ERROR;
    std::shared_ptr<PhoenixType> elementType = nullptr; // used when kind == TypeKind::LIST

    static PhoenixType makePrimitive(TypeKind k)
    {
        return PhoenixType{k, nullptr};
    }

    static PhoenixType makeList(const PhoenixType &inner)
    {
        return PhoenixType{TypeKind::LIST, std::make_shared<PhoenixType>(inner)};
    }

    bool equals(const PhoenixType &other) const
    {
        if (kind != other.kind)
            return false;
        if (kind == TypeKind::LIST)
        {
            if (!elementType || !other.elementType)
                return false;
            return elementType->equals(*other.elementType);
        }
        return true;
    }

    std::string toString() const
    {
        switch (kind)
        {
        case TypeKind::INTEGER:
            return "Integer";
        case TypeKind::FLOAT:
            return "Float";
        case TypeKind::BOOL:
            return "Bool";
        case TypeKind::STRING:
            return "String";
        case TypeKind::NOTHING:
            return "Nothing";
        case TypeKind::LIST:
            return "List[" + (elementType ? elementType->toString() : "?") + "]";
        case TypeKind::ERROR:
            return "<ErrorType>";
        }
        return "<Unknown>";
    }
};

enum class SymbolKind
{
    VARIABLE,
    PARAMETER,
    ROUTINE
};

struct Symbol
{
    std::string name;
    SymbolKind kind = SymbolKind::VARIABLE;
    PhoenixType type;                    // Variable/parameter type, or routine return type
    bool isConst = false;                // True for 'Const' declarations
    bool isInitialized = false;          // tracks whether 'Let' was initialized
    std::vector<PhoenixType> paramTypes; // Populated when kind == SymbolKind::ROUTINE
    int line = 0;
    int col = 0;
};

class SymbolTable
{
private:
    // index 0 is always the global scope (routines); indcies +1 for nested local scopes
    std::vector<std::unordered_map<std::string, Symbol>> scopes;

public:
    SymbolTable()
    {
        enterScope();
    }

    void enterScope()
    {
        scopes.emplace_back();
    }

    void exitScope()
    {
        if (scopes.size() > 1)
        {
            scopes.pop_back();
        }
    }

    // defines a symbol in the current scope
    // returns false if the identifier already exsists in the exact scope
    bool define(const Symbol &sym)
    {
        auto &currentScope = scopes.back();

        if (currentScope.find(sym.name) != currentScope.end())
            return false; // meaning: identifier already exists in the scope

        currentScope[sym.name] = sym;
        return true;
    }

    // Defines a routine signature directly in the global scope (part 1)
    bool defineGlobal(const Symbol &sym)
    {
        auto &globalScope = scopes.front();

        if (globalScope.find(sym.name) != globalScope.end())
            return false;

        globalScope[sym.name] = sym;
        return true;
    }

    // searches from the innermost active scope outward to global scope
    Symbol *resolve(const std::string &name)
    {
        for (auto it = scopes.rbegin(); it != scopes.rend(); it++)
        {
            auto found = it->find(name);
            if (found != it->end())
            {
                return &found->second; // when found, returns the symbol
            }
        }
        return nullptr;
    }

    // checks only the current scope (looks for duplicate paramters and declaration checks)
    Symbol *resolveLocal(const std::string &name)
    {
        auto &currentScope = scopes.back();
        auto found = currentScope.find(name);
        return (found != currentScope.end()) ? &found->second : nullptr;
    }

    // Prints all currently active scopes from global (0) down to the innermost block
    void printActiveScopes(const std::string &header) const
    {
        std::cout << "\n=== Symbol Table Snapshot: " << header << " ===\n";
        for (size_t level = 0; level < scopes.size(); ++level)
        {
            std::cout << "[Scope Level " << level
                      << (level == 0 ? " - Global" : " - Local") << "]\n";

            if (scopes[level].empty())
            {
                std::cout << "  (empty)\n";
                continue;
            }

            std::cout << "  " << std::left
                      << std::setw(18) << "Name"
                      << std::setw(12) << "Kind"
                      << std::setw(20) << "Type"
                      << std::setw(8) << "Const"
                      << std::setw(8) << "Init"
                      << "Details\n";
            std::cout << "  " << std::string(74, '-') << "\n";

            for (const auto &entry : scopes[level])
            {
                const Symbol &s = entry.second;
                std::string kindStr = (s.kind == SymbolKind::ROUTINE)     ? "Routine"
                                      : (s.kind == SymbolKind::PARAMETER) ? "Param"
                                                                          : "Var";

                std::string details = "Line " + std::to_string(s.line);
                if (s.kind == SymbolKind::ROUTINE)
                {
                    details += " | Params: (";
                    for (size_t i = 0; i < s.paramTypes.size(); ++i)
                    {
                        if (i > 0)
                            details += ", ";
                        details += s.paramTypes[i].toString();
                    }
                    details += ")";
                }

                std::cout << "  " << std::left
                          << std::setw(18) << s.name
                          << std::setw(12) << kindStr
                          << std::setw(20) << s.type.toString()
                          << std::setw(8) << (s.isConst ? "Yes" : "No")
                          << std::setw(8) << (s.isInitialized ? "Yes" : "No")
                          << details << "\n";
            }
        }
    }
};