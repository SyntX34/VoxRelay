# Contributing to VoxRelay

Thank you for your interest in contributing to **VoxRelay** (`https://github.com/SyntX34/VoxRelay`).

## Getting Started

1. Fork the repository on GitHub: [https://github.com/SyntX34/VoxRelay](https://github.com/SyntX34/VoxRelay)
2. Clone your fork:
   ```bash
   git clone https://github.com/SyntX34/VoxRelay.git
   cd VoxRelay
   ```
3. Build and run tests locally:
   ```bash
   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
   cmake --build build
   ctest --test-dir build --output-on-failure
   ```

## Guidelines

- Target **C++20** with zero warnings under `-Wall -Wextra -Wpedantic` (GCC/Clang) and `/W4` (MSVC).
- Keep dependencies minimal so the project builds cleanly on both Windows and Linux without external C++ package managers.
- Write clear, conventional commit messages (e.g., `feat: ...`, `fix: ...`, `docs: ...`).
- Ensure all unit tests pass before opening a pull request.

## Reporting Issues

Open an issue at [https://github.com/SyntX34/VoxRelay/issues](https://github.com/SyntX34/VoxRelay/issues) with your OS, compiler version, steps to reproduce, and relevant log output.
