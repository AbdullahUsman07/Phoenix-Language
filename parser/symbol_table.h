// symbol_table.h
#pragma once

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

enum class TypeKind
{
    INTEGER,
    FLOAT,
    BOOL,
    STRING,
    NOTHING,
    LIST,
    ERROR // Fallback marker type used to prevent chain-reaction errors after a failed lookup
};

struct PhoenixType
{
    TypeKind kind = TypeKind::ERROR;
    std::shared_ptr<PhoenixType> elementType = nullptr; // Used when kind == TypeKind::LIST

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
    bool isInitialized = false;          // Tracks whether 'Let' was initialized
    std::vector<PhoenixType> paramTypes; // Populated when kind == SymbolKind::ROUTINE
    int line = 0;
    int col = 0;
};

struct Scope
{
    int id = 0;
    int depth = 0;
    std::string label;
    Scope *parent = nullptr;
    std::unordered_map<std::string, Symbol> symbols;
    std::vector<std::unique_ptr<Scope>> children;

    Scope(int scopeId, int scopeDepth, std::string scopeLabel, Scope *parentScope = nullptr)
        : id(scopeId), depth(scopeDepth), label(std::move(scopeLabel)), parent(parentScope) {}
};

class SymbolTable
{
private:
    std::unique_ptr<Scope> root;
    Scope *current = nullptr;
    int nextScopeId = 0;

    void printScopeTable(const Scope &scope, const std::string &indent) const
    {
        std::cout << "\n" << indent << "[Scope #" << scope.id
                  << " | Level " << scope.depth
                  << " | " << scope.label;
        if (scope.parent)
        {
            std::cout << " | Parent: #" << scope.parent->id;
        }
        std::cout << "]\n";

        if (scope.symbols.empty())
        {
            std::cout << indent << "  (empty)\n";
            return;
        }

        std::cout << indent << "  " << std::left
                  << std::setw(18) << "Name"
                  << std::setw(12) << "Kind"
                  << std::setw(22) << "Type"
                  << std::setw(8) << "Const"
                  << std::setw(8) << "Init"
                  << "Details\n";
        std::cout << indent << "  " << std::string(78, '-') << "\n";

        for (const auto &entry : scope.symbols)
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

            std::cout << indent << "  " << std::left
                      << std::setw(18) << s.name
                      << std::setw(12) << kindStr
                      << std::setw(22) << s.type.toString()
                      << std::setw(8) << (s.isConst ? "Yes" : "No")
                      << std::setw(8) << (s.isInitialized ? "Yes" : "No")
                      << details << "\n";
        }
    }

    void printScopeSubtree(const Scope &scope) const
    {
        std::string indent(static_cast<size_t>(scope.depth) * 2, ' ');
        printScopeTable(scope, indent);

        for (const auto &child : scope.children)
        {
            if (child)
            {
                printScopeSubtree(*child);
            }
        }
    }

public:
    SymbolTable()
    {
        root = std::make_unique<Scope>(nextScopeId++, 0, "Global", nullptr);
        current = root.get();
    }

    // Creates and enters a child scope under `current`, returning a stable pointer to it
    Scope *enterScope(const std::string &label = "Block")
    {
        auto child = std::make_unique<Scope>(nextScopeId++, current->depth + 1, label, current);
        Scope *rawPtr = child.get();
        current->children.push_back(std::move(child));
        current = rawPtr;
        return rawPtr;
    }

    // Moves back up to the parent scope WITHOUT deleting the exited scope
    void exitScope()
    {
        if (current && current->parent)
        {
            current = current->parent;
        }
    }

    Scope *getCurrent() const { return current; }
    const Scope *getRoot() const { return root.get(); }

    // Defines a symbol in the current scope.
    // Returns false if the identifier already exists in this exact scope.
    bool define(const Symbol &sym)
    {
        if (current->symbols.find(sym.name) != current->symbols.end())
        {
            return false;
        }
        current->symbols[sym.name] = sym;
        return true;
    }

    // Defines a routine signature directly in the global scope (Pass 1).
    bool defineGlobal(const Symbol &sym)
    {
        if (root->symbols.find(sym.name) != root->symbols.end())
        {
            return false;
        }
        root->symbols[sym.name] = sym;
        return true;
    }

    // Searches upward through parent pointers only, keeping sibling scopes isolated.
    Symbol *resolve(const std::string &name)
    {
        for (Scope *s = current; s != nullptr; s = s->parent)
        {
            auto found = s->symbols.find(name);
            if (found != s->symbols.end())
            {
                return &found->second;
            }
        }
        return nullptr;
    }

    // Lookup starting from any saved AST node's Scope* (useful during C++ code generation)
    const Symbol *resolveFrom(const Scope *startScope, const std::string &name) const
    {
        for (const Scope *s = startScope; s != nullptr; s = s->parent)
        {
            auto found = s->symbols.find(name);
            if (found != s->symbols.end())
            {
                return &found->second;
            }
        }
        return nullptr;
    }

    // Checks only the current scope (duplicate parameter or local redeclaration checks).
    Symbol *resolveLocal(const std::string &name)
    {
        auto found = current->symbols.find(name);
        return (found != current->symbols.end()) ? &found->second : nullptr;
    }

    // Prints only the active chain from global (0) down to `current`
    void printActiveScopes(const std::string &header) const
    {
        std::vector<const Scope *> chain;
        for (const Scope *s = current; s != nullptr; s = s->parent)
        {
            chain.push_back(s);
        }
        std::reverse(chain.begin(), chain.end());

        std::cout << "\n=== Active Symbol Table Snapshot: " << header << " ===\n";
        for (const Scope *s : chain)
        {
            printScopeTable(*s, "");
        }
    }

    // Prints the entire preserved scope tree after semantic analysis completes
    void printAllScopes() const
    {
        std::cout << "\n=== Complete Preserved Symbol Table (Scope Tree) ===\n";
        if (root)
        {
            printScopeSubtree(*root);
        }
    }
};