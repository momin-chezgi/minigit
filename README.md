# minigit
An educational project aimed at building a minimal Git-like version control system.

## Build and test

Requirements:
- C++17 compiler
- GNU Make

```sh
make run
```

This target builds the dispatcher skeleton, checks every public header and module
translation unit, runs the queue, stack, and sorting tests, and starts the
`minigit` executable.
