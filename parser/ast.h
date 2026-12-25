
#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "symbol_table.h"


enum class UnaryOp
{
    NEGATE, // -
    NOT // !
};

enum class BinaryOp
{
    ADD, // '+'
    SUB, // '-'
    MUL, // '*'
    DIV, // '/'
    EQ,  // '=='
    NEQ, // '!='
    LT,  // '<'
    LTE, // '<='
    GT,  // '>'
    GTE, // '>='
    AND, // 'AND'
    OR   // 'OR'
};

enum class LiteralKind
{
    INT,
    FLOAT,
    BOOL,
    STRING
};

// ====================
// Base AST Nodes

struct ASTNode
{
    int line = 0;
    int col = 0;

    ASTNode(int l = 0, int c = 0): line(l), col(c){}
    virtual ~ASTNode() = default;
};

struct ExprNode: public ASTNode
{
    PhoenixType inferredType;
    ExprNode(int l = 0, int c = 0): ASTNode(l,c){}
};

struct StmtNode: public ASTNode
{
    StmtNode(int l = 0, int c = 0): ASTNode(l,c){}
};

// =============================
// Expression Nodes

struct LiteralExpr: public ExprNode
{
    LiteralKind kind;
    long long intVal = 0;
    double floatVal = 0.0;
    bool boolVal = false;
    std::string strVal;

    LiteralExpr(LiteralKind k, int l, int c) : ExprNode(l, c), kind(k) {}

    static std::unique_ptr<LiteralExpr> makeInt(long long v, int l, int c)
    {
        auto node = std::make_unique<LiteralExpr>(LiteralKind::INT, l, c);
        node->intVal = v;
        return node;
    }

    static std::unique_ptr<LiteralExpr> makeFloat(double v, int l, int c)
    {
        auto node = std::make_unique<LiteralExpr>(LiteralKind::FLOAT, l,c);
        node->floatVal = v;
        return node;
    }

    static std::unique_ptr<LiteralExpr> makeBool(bool v, int l, int c)
    {
        auto node = std::make_unique<LiteralExpr>(LiteralKind::BOOL, l, c);
        node->boolVal = v;
        return node;
    }

    static std::unique_ptr<LiteralExpr> makeString(std::string v, int l, int c)
    {
        auto node = std::make_unique<LiteralExpr>(LiteralKind::STRING, l, c);
        node->strVal = std::move(v);
        return node;
    }
};

struct VarExpr: public ExprNode
{
    std::string name;
    Symbol *resolvedSymbol = nullptr;

    VarExpr(std::string n, int l, int c): ExprNode(l, c), name(std::move(n)){}
};

struct UnaryExpr: public ExprNode
{
    UnaryOp op;
    std::unique_ptr<ExprNode> right;

    UnaryExpr(UnaryOp o, std::unique_ptr<ExprNode> r, int l, int c): ExprNode(l, c), op(o), right(std::move(r)){}
};

struct BinaryExpr: public ExprNode
{
    std::unique_ptr<ExprNode> left;
    BinaryOp op;
    std::unique_ptr<ExprNode> right;

    BinaryExpr(std::unique_ptr<ExprNode>lhs, BinaryOp o, std::unique_ptr<ExprNode>rhs, int l, int c):
        ExprNode(l, c), left(std::move(lhs)), op(o), right(std::move(rhs)){}
};

// Represents PostfixExpr routine calls: callee{ arg1, arg2 }
struct CallExpr : public ExprNode
{
    std::unique_ptr<ExprNode> callee;
    std::vector<std::unique_ptr<ExprNode>> args;
    Symbol *resolvedSymbol = nullptr;

    CallExpr(std::unique_ptr<ExprNode> fn, std::vector<std::unique_ptr<ExprNode>> a, int l, int c)
        : ExprNode(l, c), callee(std::move(fn)), args(std::move(a)) {}
};

// Represents PostfixExpr list indexing: target[index]
struct IndexExpr : public ExprNode
{
    std::unique_ptr<ExprNode> target;
    std::unique_ptr<ExprNode> index;

    IndexExpr(std::unique_ptr<ExprNode> t, std::unique_ptr<ExprNode> i, int l, int c):
        ExprNode(l, c), target(std::move(t)), index(std::move(i)) {}
};

// Represents ListLiteral [expr1, expr2, ...]
struct ListLiteralExpr : public ExprNode
{
    std::vector<std::unique_ptr<ExprNode>> elements;

    ListLiteralExpr(std::vector<std::unique_ptr<ExprNode>> e, int l, int c):
        ExprNode(l, c), elements(std::move(e)) {}
};

// Represents InputExpr inside expressions: Input{}
struct InputExpr : public ExprNode
{
    InputExpr(int l, int c) : ExprNode(l, c) {}
};

// ======================
// Statement Nodes

struct BlockStmt : public StmtNode
{
    std::vector<std::unique_ptr<StmtNode>> statements;
    Scope *scope = nullptr;

    BlockStmt(std::vector<std::unique_ptr<StmtNode>> stmts, int l, int c):
        StmtNode(l, c), statements(std::move(stmts)) {}
};

// Unified node for ConstDeclStmt, LetDeclStmt, and short 'ID : Type [ = Expr ]' declarations
struct VarDeclStmt : public StmtNode
{
    std::string name;
    PhoenixType declaredType;
    std::unique_ptr<ExprNode> initializer; // nullptr if omitted in 'Let' or 'ID : Type'
    bool isConst = false;
    Symbol *resolvedSymbol = nullptr;

    VarDeclStmt(std::string n, PhoenixType t, std::unique_ptr<ExprNode> init, bool constant, int l, int c)
        : StmtNode(l, c),
          name(std::move(n)),
          declaredType(std::move(t)),
          initializer(std::move(init)),
          isConst(constant) {}
};

// Represents ID { "[" Expression "]" } "=" Expression
struct AssignStmt : public StmtNode
{
    std::string targetName;
    std::vector<std::unique_ptr<ExprNode>> indices; // Empty for scalar assignment; non-empty for list element assignment
    std::unique_ptr<ExprNode> value;
    Symbol *resolvedSymbol = nullptr;

    AssignStmt(std::string target,
               std::vector<std::unique_ptr<ExprNode>> idx,
               std::unique_ptr<ExprNode> val,
               int l,
               int c)
        : StmtNode(l, c),
          targetName(std::move(target)),
          indices(std::move(idx)),
          value(std::move(val)) {}
};

// Represents standalone routine call statement: ID "{" [ ArgList ] "}" "~"
struct CallStmt : public StmtNode
{
    std::string callee;
    std::vector<std::unique_ptr<ExprNode>> args;
    Symbol *resolvedSymbol = nullptr;

    CallStmt(std::string fnName, std::vector<std::unique_ptr<ExprNode>> a, int l, int c)
        : StmtNode(l, c), callee(std::move(fnName)), args(std::move(a)) {}
};


struct CheckBranch
{
    std::unique_ptr<ExprNode> condition;
    std::unique_ptr<BlockStmt> block;
    int line = 0;
    int col = 0;
};

// Represents Check { cond } ( ... ) { CheckIf { cond } ( ... ) } [ Otherwise ( ... ) ]
struct CheckStmt : public StmtNode
{
    std::vector<CheckBranch> branches;          // Index 0 = Check; Indices 1+ = CheckIf clauses
    std::unique_ptr<BlockStmt> otherwiseBlock;  // nullptr if Otherwise is omitted

    CheckStmt(std::vector<CheckBranch> br, std::unique_ptr<BlockStmt> otherwiseBlk, int l, int c)
        : StmtNode(l, c), branches(std::move(br)), otherwiseBlock(std::move(otherwiseBlk)) {}
};

struct WhileStmt : public StmtNode
{
    std::unique_ptr<ExprNode> condition;
    std::unique_ptr<BlockStmt> body;

    WhileStmt(std::unique_ptr<ExprNode> cond, std::unique_ptr<BlockStmt> b, int l, int c)
        : StmtNode(l, c), condition(std::move(cond)), body(std::move(b)) {}
};

struct ForStmt : public StmtNode
{
    std::unique_ptr<StmtNode> init;       // Holds either VarDeclStmt or AssignStmt
    std::unique_ptr<ExprNode> condition;
    std::unique_ptr<AssignStmt> update;
    std::unique_ptr<BlockStmt> body;
    Scope *scope = nullptr;

    ForStmt(std::unique_ptr<StmtNode> i,
            std::unique_ptr<ExprNode> cond,
            std::unique_ptr<AssignStmt> upd,
            std::unique_ptr<BlockStmt> b,
            int l,
            int c)
        : StmtNode(l, c),
          init(std::move(i)),
          condition(std::move(cond)),
          update(std::move(upd)),
          body(std::move(b)) {}
};


struct WhenClause
{
    std::unique_ptr<ExprNode> caseLiteral; // Holds LiteralExpr or UnaryExpr(NEGATE, LiteralExpr)
    std::unique_ptr<BlockStmt> block;
    int line = 0;
    int col = 0;
};

struct MulticaseStmt : public StmtNode
{
    std::unique_ptr<ExprNode> selector;
    std::vector<WhenClause> cases;
    std::unique_ptr<BlockStmt> defaultBlock; // nullptr if Default is omitted

    MulticaseStmt(std::unique_ptr<ExprNode> sel,
                  std::vector<WhenClause> cs,
                  std::unique_ptr<BlockStmt> defBlk,
                  int l,
                  int c)
        : StmtNode(l, c),
          selector(std::move(sel)),
          cases(std::move(cs)),
          defaultBlock(std::move(defBlk)) {}
};

struct ShowStmt : public StmtNode
{
    std::unique_ptr<ExprNode> expression;

    ShowStmt(std::unique_ptr<ExprNode> expr, int l, int c)
        : StmtNode(l, c), expression(std::move(expr)) {}
};

// Represents Input { ID { "[" Expression "]" } } ~
struct InputStmt : public StmtNode
{
    std::string targetName;
    std::vector<std::unique_ptr<ExprNode>> indices;
    Symbol *resolvedSymbol = nullptr;

    InputStmt(std::string target, std::vector<std::unique_ptr<ExprNode>> idx, int l, int c)
        : StmtNode(l, c), targetName(std::move(target)), indices(std::move(idx)) {}
};

struct ReturnStmt : public StmtNode
{
    std::unique_ptr<ExprNode> value; // nullptr for bare 'Return~'

    ReturnStmt(std::unique_ptr<ExprNode> val, int l, int c)
        : StmtNode(l, c), value(std::move(val)) {}
};

struct HaltStmt : public StmtNode
{
    HaltStmt(int l, int c) : StmtNode(l, c) {}
};

struct SkipStmt : public StmtNode
{
    SkipStmt(int l, int c) : StmtNode(l, c) {}
};

// ===================================
// Program & Routine Declaration Nodes

struct ParamNode
{
    std::string name;
    PhoenixType type;
    int line = 0;
    int col = 0;
};

struct RoutineDeclNode : public ASTNode
{
    std::string name;
    std::vector<ParamNode> params;
    PhoenixType returnType;
    std::unique_ptr<BlockStmt> body;
    Scope *scope = nullptr;

    RoutineDeclNode(std::string n,
                    std::vector<ParamNode> p,
                    PhoenixType ret,
                    std::unique_ptr<BlockStmt> b,
                    int l,
                    int c)
        : ASTNode(l, c),
          name(std::move(n)),
          params(std::move(p)),
          returnType(std::move(ret)),
          body(std::move(b)) {}
};

struct ProgramNode : public ASTNode
{
    std::vector<std::unique_ptr<RoutineDeclNode>> routines;

    ProgramNode(std::vector<std::unique_ptr<RoutineDeclNode>> r = {})
        : ASTNode(1, 1), routines(std::move(r)) {}
};