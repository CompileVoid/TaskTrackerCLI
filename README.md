# TaskTrackerCLI

TaskTrackerCLI is an interactive task manager written in modern C++23. It
runs in a console loop, keeps tasks in memory while the application is active,
and persists the complete manager state to a local JSON file.

The project uses only the C++ standard library. JSON serialization, parsing,
validation, Unicode escape handling, and persistence are implemented without
third-party libraries.

## Features

- Add tasks with a title and an optional description.
- List all tasks in their creation order.
- Rename tasks and update or clear their descriptions.
- Change a task status between `todo`, `in-progress`, and `done`.
- Delete tasks by ID.
- Preserve unique, non-reused task IDs between application runs.
- Store creation and update timestamps as Unix milliseconds.
- Load and save UTF-8 JSON data.
- Detect malformed JSON and invalid persisted state.
- Handle invalid commands, IDs, missing tasks, and no-change updates.
- Exit safely on an explicit command or end-of-input.

## Console interface

```text
Task Tracker
1. List tasks
2. Add task
3. Remove task
4. Rename task
5. Update description
6. Update status
0. Exit
Choice:
```

## Architecture

The program is divided into three main components:

- `ConsoleApp` handles interaction with input and output streams.
- `TaskManager` owns tasks and enforces domain rules.
- `JsonTaskStorage` loads, validates, and saves persistent state.

This separation keeps console interaction, business logic, and file I/O
independent and allows each component to be tested separately.

```text
ConsoleApp -> TaskManager -> TaskManagerState -> JsonTaskStorage
```

## Project structure

```text
TaskTrackerCLI/
|-- include/                 Public headers
|-- src/                     Application implementation
|-- test/                    Unit and integration tests
|-- main.cpp                 Composition root
|-- CMakeLists.txt           Build configuration
```

## Requirements

- A compiler with C++23 support.
- CMake 3.31 or newer.

The project is currently developed and tested on Windows with MSVC.

## Build

From the project root:

```powershell
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --config Release
```

With a multi-configuration generator such as Visual Studio, run:

```powershell
.\build\Release\TaskTrackerCLI.exe
```

With a single-configuration generator such as Ninja, the executable is
normally located directly in `build`:

```powershell
.\build\TaskTrackerCLI.exe
```

## Tests

```powershell
ctest --test-dir build --config Release --output-on-failure
```

The test suite covers:

- task creation and mutations;
- ID allocation and restoration;
- JSON serialization, parsing, validation, and Unicode;
- storage failures and round trips;
- interactive console commands, errors, and EOF handling.

## Data format

The JSON root stores the format version, the next available task ID, and all
tasks:

```json
{
  "version": 1,
  "nextId": 2,
  "tasks": [
    {
      "id": 1,
      "title": "Write tests",
      "description": "Cover the console interface",
      "status": "in-progress",
      "createdAtUnixMs": 1735689600000,
      "updatedAtUnixMs": 1735689660000
    }
  ]
}
```

`tasks.json` contains user data and is intentionally excluded from version
control.

## License

This project is available under the MIT License. See [LICENSE](LICENSE).
