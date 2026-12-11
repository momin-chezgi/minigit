# minigit

An educational project aimed at building a minimal Git-like version control system in C++17.

## Build and test

Requirements:
- C++17 compiler
- GNU Make

```sh
make all   # build every test executable, run header/module checks, build minigit
make run   # build everything and run all test suites
```

`make run` executes the stack, queue, sorting, commit/branch repository, FNV-1a,
repository storage, and repository persistence tests. It does not launch the
`minigit` executable; full CLI composition is still being integrated.
