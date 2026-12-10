# Tiny C Subset Compiler

A small educational compiler written in C. It parses a deliberately limited,
C-like language, generates C source, and asks GCC to build a Windows executable.
It is a learning project, not a compiler for standard C.

## Requirements

- Windows
- GCC for MinGW, available as `gcc` on `PATH`

GCC is used both to build this compiler and as its code-generation backend.

## Build and run

From the project directory:

```cmd
gcc -std=c11 -Wall -Wextra compiler.c -o tinycc.exe
tinycc.exe examples\arithmetic.tc
examples\arithmetic.exe
```

The sample prints `42`. The compiler also leaves the generated C file next to
the input as `examples\arithmetic.tc.generated.c`, so you can inspect its output.
To choose a different executable name, pass it as the second argument:

```cmd
tinycc.exe examples\arithmetic.tc result.exe
```

## Supported language

Programs use this shape:

```c
int main() {
    int answer = 6 * 7;
    print(answer);
    return 0;
}
```

Supported features:

- `int` variables with an initial value and later assignment
- Integer literals and variable references
- `+`, `-`, `*`, `/`, `%`, unary `+`/`-`, and parentheses
- `print(expression);`, which prints one integer and a newline
- A final `return expression;`
- `//` and `/* ... */` comments

The compiler checks for undeclared and duplicate variables. It does not support
the full C language: there are no floats, strings, `printf`, conditionals,
loops, functions, arrays, or preprocessor directives.

## Tests

Run the Windows test script from the project directory:

```cmd
tests\run_tests.bat
```

It builds the compiler, checks the sample program's output, and verifies that
invalid programs are rejected.
