# Phoenix Language Grammar Specification

This document contains the formal Context-Free Grammar (CFG) specification for **Phoenix**, an imperative programming language designed for deterministic lexical scanning and LL(1) recursive descent parsing.

The grammar is defined in Extended Backus-Naur Form (EBNF) and has been engineered to eliminate ambiguity:
- **Left-Factored Statements**: Eliminates non-deterministic lookahead during statement parsing.
- **Left-Recursion Eliminated**: Enables direct implementation in top-down recursive descent parsers.
- **Stratified Expression Precedence**: Enforces mathematical operator precedence directly through structural hierarchy.

---

## 📌 Structural & Delimiter Highlights

- **Routines**: Declared with `Routine ID { ... } -> ReturnType ( ... )`.
- **Blocks**: Parenthesized scopes `( Statement1 Statement2 )`.
- **Conditions & Arguments**: Wrapped in curly braces `{ condition }` or `{ arg1, arg2 }`.
- **Statement Termination**: Tilde (`~`) terminates variable declarations, assignments, function calls, I/O operations, and jump statements.

---

## 📜 Complete EBNF Grammar Specification

```ebnf
(* ========================================================================== *)
(* 1. High-Level Program & Routine Structure                                  *)
(* ========================================================================== *)

Program             = { RoutineDef } EOF;

RoutineDef          = "Routine" ID "{" [ ParamList ] "}" "->" ReturnType Block ;
ParamList           = Param { "," Param } ;
Param               = ID ":" Type ;

ReturnType          = Type ;
Type                = PrimitiveType | ListType ;
PrimitiveType       = "Integer" | "Float" | "Bool" | "String" | "Nothing" ;
ListType            = "List" "[" Type "]" ;

Block               = "(" { Statement } ")" ;


(* ========================================================================== *)
(* 2. Statement Rules (Left-Factored & Unambiguous)                          *)
(* ========================================================================== *)

Statement           = ConstDeclStmt
                    | LetDeclStmt
                    | VarOrAssignOrCallStmt
                    | CheckStmt
                    | WhileLoopStmt
                    | ForLoopStmt
                    | MulticaseStmt
                    | BuiltinStmt
                    | JumpStmt ;

ConstDeclStmt       = "Const" ID ":" Type "=" Expression "~" ;

LetDeclStmt         = "Let" ID ":" Type [ "=" Expression ] "~" ;

VarOrAssignOrCallStmt = ID ( VarDeclTail | AssignOrCallTail ) "~" ;
VarDeclTail         = ":" Type [ "=" Expression ] ;
AssignOrCallTail    = { "[" Expression "]" } "=" Expression
                    | "{" [ ArgList ] "}" ;

ArgList             = Expression { "," Expression } ;

CheckStmt           = "Check" "{" Expression "}" Block { CheckIfClause } [ OtherwiseClause ] ;
CheckIfClause       = "CheckIf" "{" Expression "}" Block ;
OtherwiseClause     = "Otherwise" Block ;

WhileLoopStmt       = "WhileLoop" "{" Expression "}" Block ;

ForLoopStmt         = "ForLoop" "{" ForInit "~" Expression "~" ForUpdate "}" Block ;
ForInit             = "Let" ID ":" Type [ "=" Expression ]
                    | ID ( VarDeclTail | AssignTailNoTilde ) ;
ForUpdate           = ID AssignTailNoTilde ;
AssignTailNoTilde   = { "[" Expression "]" } "=" Expression ;

MulticaseStmt       = "Multicase" "{" Expression "}" "(" { WhenClause } [ DefaultClause ] ")" ;
WhenClause          = "When" CaseLiteral Block ;
DefaultClause       = "Default" Block ;
CaseLiteral         = [ "-" ] ( INT_LITERAL | FLOAT_LITERAL )
                    | STRING_LITERAL
                    | "True"
                    | "False" ;

BuiltinStmt         = ShowStmt | InputStmt ;
ShowStmt            = "Show" "{" Expression "}" "~" ;
InputStmt           = "Input" "{" ID { "[" Expression "]" } "}" "~" ;

JumpStmt            = ReturnStmt | HaltStmt | SkipStmt ;
ReturnStmt          = "Return" [ Expression ] "~" ;
HaltStmt            = "Halt" "~" ;
SkipStmt            = "Skip" "~" ;


(* ========================================================================== *)
(* 3. Expression Rules (Stratified Precedence, Left-Recursion Eliminated)     *)
(* ========================================================================== *)

Expression          = LogicalOrExpr ;

LogicalOrExpr       = LogicalAndExpr { "OR" LogicalAndExpr } ;

LogicalAndExpr      = EqualityExpr { "AND" EqualityExpr } ;

EqualityExpr        = RelationalExpr { ( "==" | "!=" ) RelationalExpr } ;

RelationalExpr      = AdditiveExpr { ( "<" | "<=" | ">" | ">=" ) AdditiveExpr } ;

AdditiveExpr        = MultiplicativeExpr { ( "+" | "-" ) MultiplicativeExpr } ;

MultiplicativeExpr  = UnaryExpr { ( "*" | "/" ) UnaryExpr } ;

UnaryExpr           = ( "-" | "!" ) UnaryExpr
                    | PrimaryExpr ;

PrimaryExpr         = PostfixExpr ;

PostfixExpr         = Atom { PostfixSuffix } ;
PostfixSuffix       = "[" Expression "]"
                    | "{" [ ArgList ] "}" ;

Atom                = Literal
                    | ID
                    | InputExpr
                    | ListLiteral
                    | "(" Expression ")" ;
InputExpr           = "Input" "{" "}" ;

ListLiteral         = "[" [ Expression { "," Expression } ] "]" ;

Literal             = INT_LITERAL
                    | FLOAT_LITERAL
                    | STRING_LITERAL
                    | "True"
                    | "False" ;

