# Phoenix Programming Language Specification

## 1. Introduction
This document outlines the syntax, semantics, and lexical specifications of a custom statically typed language designed for a compiler construction project. The language enforces clean lexical boundaries between keywords, identifiers, and blocks to simplify scanner and parser implementation.

---

## 2. Lexical Rules, Comments & Identifiers

### 2.1 Reserved Keywords
All reserved keywords begin with an uppercase English letter (`[A-Z]`).
* **Data Types:** `Integer`, `Float`, `Bool`, `String`, `Nothing`, `List`
* **Variable Qualifiers:** `Let`, `Const`
* **Control Flow:** `Check`, `CheckIf`, `Otherwise`, `Multicase`, `When`, `Default`
* **Loops:** `WhileLoop`, `ForLoop`, `Halt`, `Skip`
* **Subroutines:** `Routine`, `Return`
* **I/O & Literals:** `Show`, `Input`, `True`, `False`
* **Logical Operators:** `AND`, `OR`

### 2.2 Comments
Comments are discarded during lexical analysis (scanning) and do not produce tokens in the AST.
* **Single-Line Comments:** Begin with `*=*` and extend to the end of the current line.
  ```text
  *=* This is a single-line comment.
  Let _count : Integer = 10~ *=* Trailing inline comment.
  ```
* **Multi-Line Comments:** Enclosed between `*_*` delimiters and can span multiple lines.
  ```text
  *_*
      This is a multi-line comment.
      It spans across multiple lines.
  *_*
  ```

### 2.3 Identifier Rules
All user-defined symbols (variables, constants, routines) must satisfy:
* **Prefix Requirement:** Every identifier must begin with an underscore (`_`).
* **Body Characters:** After the leading `_`, characters may consist of `a-z`, `A-Z`, `0-9`, and `_`.
* **Regular Expression:** `^_[a-zA-Z0-9_]+$`
* **Case Sensitivity:** Identifiers are strictly case-sensitive (`_value` and `_Value` are distinct).

---

## 3. Delimiters & Statement Structure

The language distinguishes between **atomic statements** and **compound statements/blocks**:

* `~` : **Statement Terminator**; strictly terminates atomic/simple statements (declarations, assignments, routine calls, `Return`, `Halt`, `Skip`, `Show`, `Input`).
* `( )` : **Block Delimiters**; define lexical scopes and enclose statement sequences for compound bodies (`Routine`, `Check`, `WhileLoop`, `ForLoop`, `Multicase`, and standalone local blocks).
* `{ }` : **Expression & Parameter Delimiters**; enclose boolean guard expressions, loop control headers, routine parameter declarations, routine call arguments, and arithmetic grouping.
* `[ ]` : **Collection Delimiters**; enclose type parameters (generics) and array index offsets.
* `:` : **Type Annotation Delimiter**; binds an identifier to its declared type.
* `->` : **Return Type Delimiter**; specifies routine output types.
* `,` : **Element & Parameter Separator**.

---

## 4. Variable Declarations & Mutability

Variables and constants require explicit type annotations.

### 4.1 Declaration Rules (`Let` vs. `Const`)
* **Default Declaration (`Let`):** The `Let` keyword declares a mutable variable. Writing `Let` is **optional**. If omitted, the declaration defaults to mutable `Let`.
* **Uninitialized Declarations:** Mutable variables may be declared without an immediate assignment. They default to their type's zero-value (`0`, `0.0`, `False`, `""`, `[]`).
* **Constant Declaration (`Const`):** The `Const` keyword defines an immutable binding. Declaring a `Const` **requires** an immediate initialization value. Omitting the value triggers a compile-time syntax error.

```text
*=* Mutable declaration with explicit 'Let' and initialization:
Let _score : Integer = 100~

*=* Mutable declaration with explicit 'Let' without initialization:
Let _buffer : String~

*=* Mutable declaration omitting 'Let' (defaults to Let):
_counter : Integer = 0~
_unassignedVar : Float~

*=* Immutable declaration (Const requires immediate initialization):
Const _pi : Float = 3.14159~
*=* Const _maxUsers : Integer~  <-- ERROR: Const must be initialized at declaration
```

---

## 5. Data Types & Multi-Dimensional Arrays

### 5.1 Primitive Data Types
* `Integer` : 32-bit signed integers.
* `Float` : 64-bit IEEE floating-point numbers.
* `Bool` : Boolean values (`True`, `False`, `1`, `0`).
* `String` : UTF-8 string sequences.
* `Nothing` : Unit type representing the absence of a value (void return).

### 5.2 Multi-Dimensional Lists (Arrays)
The `List` type is generalized recursively using generic bracket parameters `List[...]` to construct multi-dimensional arrays:

* **1-Dimensional Array:** `List[Type]`
* **2-Dimensional Array (Matrix):** `List[List[Type]]`
* **3-Dimensional Array (Tensor/Cube):** `List[List[List[Type]]]`
* **$N$-Dimensional Array:** $\underbrace{\text{List}[\text{List}[...}_{N}\text{Type}\underbrace{]...]}_{N}$

#### Declaration & Literals
```text
*=* 1D Array:
Let _vector : List[Integer] = [1, 2, 3, 4]~

*=* 2D Array (2x3 Matrix):
Let _matrix : List[List[Integer]] = [
    [1, 2, 3],
    [4, 5, 6]
]~

*=* 3D Array (2x2x2 Cube):
Let _cube : List[List[List[Integer]]] = [
    [
        [1, 2],
        [3, 4]
    ],
    [
        [5, 6],
        [7, 8]
    ]
]~

*=* Uninitialized multidimensional list:
_grid : List[List[Float]]~
```

#### Indexing & Element Access
Indices are enclosed in sequential brackets `[...]`:
```text
*=* Accessing and updating a 2D array:
Let _val : Integer = _matrix[1][2]~
_matrix[0][0] = 99~

*=* Accessing a 3D array:
Let _depthVal : Integer = _cube[1][0][1]~
```

---

## 6. Boolean Semantics & Numeric Truthiness

The language natively defines `True` and `False` as canonical boolean literals.

### 6.1 Truthiness of `1` and `0`
To facilitate binary and low-level arithmetic branching:
* The integer value `1` is treated as truthy (`True`) in boolean guard expressions.
* The integer value `0` is treated as falsy (`False`) in boolean guard expressions.
* Direct assignment to a `Bool` variable using `1` and `0` is valid:
  ```text
  Let _flagA : Bool = 1~   *=* Equivalent to True
  Let _flagB : Bool = 0~   *=* Equivalent to False
  ```
* In condition guards (`Check`, `WhileLoop`), expressions evaluating to `1` pass, and `0` fail:
  ```text
  Let _status : Integer = 1~
  Check {_status} (
      Show{"System is running"}~
  )
  ```
* Any integer other than `0` and `1` used directly in a conditional guard generates a semantic type-mismatch error.

---

## 7. Compound Statements

A **compound statement** is a control construct composed of headers followed by enclosed blocks `( ... )`.

### Key Rules:
1. **Block Delimiters:** Every compound statement block must be wrapped in `( ... )`.
2. **Termination:** Compound statements do **not** take a trailing `~` at the close of their outer block. Individual atomic statements inside the block still require `~`.
3. **Guard/Control Headers:** Guard expressions, iteration headers, and match targets must be wrapped in `{ ... }`.

### 7.1 Conditional Statements (`Check`, `CheckIf`, `Otherwise`)
```text
Check {_score >= 90.0} (
    Show{"Grade: A"}~
) CheckIf {_score >= 80.0 AND _score < 90.0} (
    Show{"Grade: B"}~
) Otherwise (
    Show{"Grade: F"}~
)
```

### 7.2 Multicase Branching
Evaluates a discrete value without fallthrough:
```text
Multicase {_statusCode} (
    When 200 (
        Show{"Status: OK"}~
    )
    When 404 (
        Show{"Status: Not Found"}~
    )
    Default (
        Show{"Status: Unknown"}~
    )
)
```

### 7.3 WhileLoop
Iterates as long as the guard expression evaluates to `True` (or `1`):
```text
_attempt : Integer = 0~
WhileLoop {_attempt < 3} (
    Show{"Retrying connection..."}~
    _attempt = _attempt + 1~
)
```

### 7.4 ForLoop
Contains a three-part iteration header separated by `~`:
```text
ForLoop {Let _i : Integer = 0~ _i < 5~ _i = _i + 1} (
    Check {_i == 2} (
        Skip~
    )
    Check {_i == 4} (
        Halt~
    )
    Show{_i}~
)
```

### 7.5 Standalone Scoped Blocks
A block `( ... )` may be used anywhere to define a local variable scope:
```text
(
    Let _temp : Integer = 50~
    Show{_temp}~
)
*=* _temp is no longer accessible outside this block.
```

---

## 8. Subroutines (Routines)

Routines are typed subprograms. 
* Parameters are defined in curly braces `{ ... }`.
* The subroutine body is defined within block delimiters `( ... )`.
* Arguments to routines are supplied within curly braces `{ ... }`.

```text
Routine _sum2D{_grid : List[List[Integer]], _rows : Integer, _cols : Integer} -> Integer (
    Let _total : Integer = 0~
    
    ForLoop {_r : Integer = 0~ _r < _rows~ _r = _r + 1} (
        ForLoop {_c : Integer = 0~ _c < _cols~ _c = _c + 1} (
            _total = _total + _grid[_r][_c]~
        )
    )
    
    Return _total~
)

Routine _logNotification{_msg : String} -> Nothing (
    Show{_msg}~
)
```

---

## 9. Complete Sample Program

```text
*_*
    Comprehensive Demonstration Program
    Illustrates:
    - Inverted bracket rules: { } for parameters/guards, ( ) for blocks
    - Single and multi-line comments
    - Const vs Let (with optional Let)
    - 2D Arrays (Matrices)
    - 1 / 0 Boolean semantics
*_*

*=* Helper routine to process a 2D matrix
Routine _displayMatrix{_matrix : List[List[Integer]], _rows : Integer, _cols : Integer} -> Nothing (
    ForLoop {_i : Integer = 0~ _i < _rows~ _i = _i + 1} (
        ForLoop {_j : Integer = 0~ _j < _cols~ _j = _j + 1} (
            Show{_matrix[_i][_j]}~
        )
    )
)

Routine _main{} -> Nothing (
    *=* Constant declaration with mandatory initialization
    Const _matrixDim : Integer = 2~
    
    *=* Default mutable declarations (Let omitted)
    _isActive : Bool = 1~       *=* 1 treated as True
    _isComplete : Bool = 0~     *=* 0 treated as False
    _uninitializedCounter : Integer~

    *=* Declaring and initializing a 2D List (2x2 Matrix)
    Let _board : List[List[Integer]] = [
        [10, 20],
        [30, 40]
    ]~

    *=* Conditional check using 1/0 truthiness and inverted brackets
    Check {_isActive} (
        Show{"System active. Processing matrix:"}~
        _displayMatrix{_board, _matrixDim, _matrixDim}~
    ) Otherwise (
        Show{"System inactive."}~
    )

    *=* Loop demonstration
    _count : Integer = 0~
    WhileLoop {_count < 2} (
        Show{"Iteration cycle:"}~
        Show{_count}~
        _count = _count + 1~
    )

    *=* Multicase demonstration
    _mode : Integer = 1~
    Multicase {_mode} (
        When 1 (
            Show{"Mode: Standard"}~
        )
        When 2 (
            Show{"Mode: Advanced"}~
        )
        Default (
            Show{"Mode: Fallback"}~
        )
    )

    Show{"Execution terminated cleanly."}~
)
```