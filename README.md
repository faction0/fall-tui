<div align="center">

# FALL-TUI
An immediate-mode C++17 terminal UI library for Linux and Windows with broad Unicode support.

![C++](https://img.shields.io/badge/C++17-%2300599C.svg?logo=c%2B%2B&logoColor=white)
![Windows](https://custom-icon-badges.demolab.com/badge/Windows-0078D6?logo=windows11&logoColor=white)
![Linux](https://img.shields.io/badge/Linux-white?logo=linux&logoColor=black&style=flat)
[![License](https://img.shields.io/badge/License-MIT-green.svg)](https://github.com/faction0/fall-tui/blob/main/LICENSE)
[![CI Status](https://github.com/faction0/fall-tui/actions/workflows/ci.yml/badge.svg)](https://github.com/faction0/fall-tui/actions/workflows/ci.yml)

[Features](#features) · [Quick Example](#quick-example) · [Widgets](#widgets) · [Build](#build) · [Integrating](#integrating-with-your-project) · [Layout](#project-layout)

</div>

## Features
- **Immediate-mode loop:** `fat::Begin()` / `fat::End()` with diff-based rendering and dirty-region repainting.

- **Windows:** Movable, resizable, and scrollable windows.

- **Unicode-aware layout:** Support for most unicodes and major scripts, such as Chinese, Japanese, Korean, Cyrillic, Thai, and more

- **Headless tests:** Self-contained unit test suite (`fall-tui-tests`) to run on no-display environments.

- **Input gathering:** All inputs sent to the terminal inbetween frames can be retrieved and processed independently or in bulk.

- **Color support:** Support for 24-bit foreground and background colors (#000000-#FFFFFF) 

- **Animations:** Built-in non-blocking animation thread, providing immediate and smooth updates

## Quick Example

```cpp
#include <chrono>
#include <thread>

#include "src/fall-tui.hpp"

int main() {
  int32_t selected = 0;
  bool enabled = true;

  // Initialize fall-tui
  fat::Start();

  while (!fat::StopRequested()) {
    // Mark beginning of new frame
    fat::Begin();

    if (fat::BeginWindow(1, "Movable window!", {40, 8})) {
      fat::Text("multiple scripts and odd characters");
      fat::Checkbox("am i toggled?", &enabled);
      fat::Dropdown(6, {"玉玲", "ヘルマフロメデイアの肋骨", "신스네이크", "Сорочинская ярмарка", "‧͙🕷～魂ཀ+", "ไทย"}, &selected);
      
      if (fat::Button("Close"))
        break;

      fat::EndWindow();
    } else { // BeginWindow returns false when a window can't spawn 
      fat::Text("too small terminal");
      fat::Text("here close button");
      
      if (fat::Button("Close"))
        break;
    }

    // Mark end of new frame and render it
    fat::End();

    // You are responsible for adding a sleep somewhere on the main loop
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
  }

  // Clean up fall-tui
  fat::Stop();
}

```

## Widgets
| Widget | Notes |
| --- | --- |
| `Text` |
| `Rect` | Boxed region |
| `Button` | Click-and-release activation |
| `Checkbox` | State bound to a given bool |
| `Slider` | Horizontal interactive slider bound to `int32_t*` |
| `TextInput` | Single-line input with arrows, backspace, and delete support |
| `Dropdown` | Dropdown singular choice menu |
| `Table` | Simple text only table with optional headers and body rows |
| `BeginTable` / `EndTable` | Advanced, resizable table, capable of holding widgets |
| `BeginWindow` / `EndWindow` | Movable, scrollable floating window |

## Build
Requires **CMake 3.16+** and a **C++17** compiler.

### Linux
```sh
cmake -S . -B build
cmake --build build
./tests/run.sh
```

### Windows (Ninja + MinGW-w64)

```powershell
cmake -S . -B build-win -G Ninja
cmake --build build-win
.\tests\run.ps1
```

> Run `.\build-win\fall-tui-demo.exe` (or `./build/fall-tui-demo`) to launch the interactive demo.

## Integrating with your project

### CMake

```cmake
add_subdirectory(libs/fall-tui)

add_executable(my-app main.cpp)
target_link_libraries(my-app PRIVATE fall-tui)
target_compile_features(my-app PRIVATE cxx_std_17)
```

This assumes the repository is checked out at `libs/fall-tui`. Include the
public API from your application:

```cpp
#include "src/fall-tui.hpp"
```

The `fall-tui` target supplies its dependencies and selects
the currently running platform for the backend. Adding the repository also defines its `fall-tui-demo` and
`fall-tui-tests` targets.

| Target | Type | Source |
| --- | --- | --- |
| `fall-tui` | Static library | `src/` |
| `fall-tui-demo` | Demo executable | `demo.cpp` |
| `fall-tui-tests` | Test executable | `tests/tests.cpp` |
| `utf8proc` | Vendored library for Unicode support | `src/libs/utf8proc/` |

### G++ / GCC (Linux)

Compile `utf8proc`, then link with `fall-tui`'s sources.
These commands also assume the repository is at `libs/fall-tui`:

```sh
# Example. You will most likely need to adapt some paths

mkdir -p build
gcc -DUTF8PROC_STATIC -Ilibs/fall-tui/src/libs/utf8proc \
  -c libs/fall-tui/src/libs/utf8proc/utf8proc.c -o build/utf8proc.o

g++ -std=c++17 -pthread -DUTF8PROC_STATIC \
  -Ilibs/fall-tui -Ilibs/fall-tui/src/libs/utf8proc \
  main.cpp \
  libs/fall-tui/src/fall-tui.cpp \
  libs/fall-tui/src/fall-tui-util.cpp \
  libs/fall-tui/src/fall-tui-internal-linux.cpp \
  libs/fall-tui/src/widgets/*.cpp \
  build/utf8proc.o -o build/my-app
```

## Project Layout

```text
./
├── CMakeLists.txt
│
├── demo.cpp    # Interactive demo client
│
├── src/
│   ├── fall-tui.hpp    # Main fat:: API
│   ├── fall-tui.cpp    # Frame loop, placement, clipping, input routing
│   │
│   ├── fall-tui-context.hpp             # Shared internal frame and window state
│   ├── fall-tui-internal.hpp            # Platform dependant declarations (ifat::)
│   ├── fall-tui-internal-linux.cpp      # Linux terminal backend
│   ├── fall-tui-internal-windows.cpp    # Windows terminal backend
│   │
│   ├── fall-tui-util.cpp    # Unicode grapheme & width helpers
│   │
│   ├── widgets/    # Separate .cpp for every widget
│   │
│   └── libs/
│       └── utf8proc/    # Vendored utf8proc v2.12.0
├── tests/
│   └── tests.cpp                    # Headless unit tests

```

