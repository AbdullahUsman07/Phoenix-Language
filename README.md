# CS-411: Compiler Construction

This repository contains the step-by-step design and implementation of the compiler for **Phoenix**, a custom-designed programming language developed for the **CS-411 Compiler Construction** course. 

The project covers the complete front-end compiler pipeline, progressing from formal language specification and deterministic finite automata design to lexical analysis and parsing.

---

## 🦅 Language Overview: Phoenix

**Phoenix** is an imperative programming language designed with unambiguous lexical boundaries and explicit structural rules.

### Key Syntax & Lexical Rules
- **Identifiers**: Prefixed with an underscore (e.g., `_counter`, `_totalAmount`).
- **Keywords**: Defined as uppercase reserved tokens (e.g., `FUNC`, `IF`, `ELSE`, `WHILE`, `RETURN`).
- **Block Delimiters**: Custom explicit scope markers for function and control flow bodies.
- **Literals & Operators**: Support for integer, floating-point, boolean, string literals, and standard arithmetic/relational operators.

<!-- 
## 🛠️ Compiler Architecture

The compilation pipeline is structured into discrete, sequential phases:

[ Phoenix Source Code ]
        │
        ▼
┌───────────────────┐
│ Lexical Analyzer  │ ──> Token Stream (DFA-driven Scanner)
└─────────┬─────────┘
          │
          ▼
┌───────────────────┐
│  Syntax Analyzer  │ ──> Parse Tree / Concrete Syntax Validation
└─────────┬─────────┘
          │
          ▼
┌───────────────────┐
│  Upcoming Phases  │ ──> Semantic Analysis ➔ ICG ➔ Optimization ➔ Code Gen
└───────────────────┘ -->

---

## 📂 Assignments & Implementation Progress

### 1. Language Definition & Formal Syntax Rules
- Established the core language specification, data types, scoping rules, and token classifications for **Phoenix**.
- Defined operational rules for variable declarations, expression evaluations, and control flow blocks.

### 2. Regular Grammar & Finite Automata
- Formulated Regular Expressions (RE) for every terminal token in the language.
- Built Non-Deterministic Finite Automata (NFA) state transition diagrams and converted them into minimized Deterministic Finite Automata (DFA) state machines for lexical validation.

### 3. Lexical Analyzer (Scanner)
- Implemented a DFA-driven lexical analyzer in C++.
- Reads **Phoenix** source files, eliminates whitespace and comments, flags illegal tokens, and generates a structured sequence of `<TokenType, Value>` tuples.

### 4. Syntax Analysis: Recursive Descent Parser
- Transformed the grammar into an LL(1) compatible Context-Free Grammar (CFG) by removing left-recursion and applying left-factoring.
- Implemented a top-down **Recursive Descent Parser** to validate the syntactic structure of input programs against **Phoenix** grammar rules.

---


