# Flit
A C++ game development toolkit.
<hr>

> \[!CAUTION]
> Flit is in early alpha and is not yet recommended for building games.

Flit is a collection of reusable components for game development. It provides building blocks without requiring
an entity-component-system (ECS) architecture or being a bare game framework.

## Goal

The goal is to have a collection of efficient tools that can be used across games without 
sacrificing control over how the game itself is structured. Flit is intended to grow into a toolkit of parts
rather than a full engine.

Flit is currently organized into four sections:

- **Core**: Provides shared foundations and interfaces for other parts of Flit to build on.
- **Systems**: Implementations of application functionality, like rendering, audio, and window management.
- **Integrations**: Components that build on top of systems to connect them with other tools or libraries.
- **Utilities**: Supporting tools and algorithms.

## Building

These instructions are for developing the early versions of the toolkit.
APIs and build configuration may change without notice.

### Requirements

- **CMake 3.25 or newer**
- A Recent **C++20 complier and standard library**
- **Git**
- **vcpkg**
- **Ninja** for Linux and macOS, or **Visual Studio 2022** for Windows

### Build and install

Run the following commands from the repository root, replacing `<preset>` with one from the table:

```bash
cmake --preset <preset>
cmake --build --preset <preset>
```

If you'd like to install the build, you can append `-install` to the preset name

| Platform      | Presets                                                            |
|---------------|--------------------------------------------------------------------|
| Linux (x64)   | `linux-core-debug`, `linux-full-debug`, `linux-full-release`       |
| Windows (x64) | `windows-core-debug`, `windows-full-debug`, `windows-full-release` |
| macOS         | `macos-core-debug`, `macos-full-debug`, `macos-full-release`       |

**Core** presets disable optional components like systems, integrations, and utilities<br>
**Full** enables all optional components except examples