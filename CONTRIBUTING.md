# Contributing

Thanks for contributing to fall-tui! Changes to the library, demo, tests,
documentation, and CI are welcome.

## Branches and pull requests

- `dev` is the integration branch. Create your working branch from `dev` and
  open a pull request targeting `dev`.
- CI runs on pushes to `main` and `dev`, not on pull requests. A failing CI
  run is permitted on `dev`, but changes should be tested and failures
  investigated.
- `main` is reserved for stable releases. Changes may reach `main` only by
  merging `dev`, and only when CI passes. Do not open feature or fix pull
  requests directly against `main`.
- Keep pull requests focused. Describe the purpose and type of change, and
  include the verification you performed. The pull request template provides
  prompts for this information.

## Development

fall-tui is a C++17 project to be mainly built with CMake. Make changes
consistent with the existing code and project conventions as stated on this
document. Add or update tests when changing behavior, and update relevant
documentation when changing user-facing behavior or build instructions.

### Build and test on Linux

```sh
cmake -S . -B build
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Alternatively, `./tests/run.sh` configures, builds, and runs the tests.

### Build and test on Windows

```powershell
cmake -S . -B build-win
cmake --build build-win --config Debug --parallel
ctest --test-dir build-win -C Debug --output-on-failure
```

Alternatively, `.\tests\run.ps1` configures, builds, and runs the tests.

## Continuous integration
The GitHub Actions workflow builds and tests on Ubuntu and Windows in Debug and
Release configurations. It runs for pushes to `main` and `dev`, but not for
pull requests. CI uses CMake to build and CTest to run the test suite.

## Coding Mandatories
- Don't use regular ints, floats and doubles. Instead, use the smallest, non greater or equal to 64 bits data type that will suffice the variable's possible purpose, like int8_t, int16_t and stuff.
- `auto` must be used only when non-trivials are not applicable
- Prefer `.at()` rather than `[]` for arrays. All maps should still be using `[]`
- Prefer `std::array` rather than `[]` when applicable
- When a value obtained from a function has to be used more than two times, create a variable to store it and use that instead. Can be applied for exactly two occurences if the obtaining function call can be interpreted as too long.

## Styling
Run `./dev/format.sh` on POSIX or `.\dev\format.ps1` on Windows. The scripts use [`dev/.clang-format`](dev/.clang-format), stop on errors, and leave each original unchanged if formatting fails or produces fewer than 10 bytes. `clang-format` must be available on `PATH`.

Besides that, (I will, personally, but you too can) take care of these:

### Variable naming

`ALLCAPSGLUED`:
  - `enum` members

`ALL_CAPS_UNDERSCORES`:
  - Compile-time known consts

`PascalCase`:
  - Functions
  - Compile-time unknown `const bool`
  - `enum` declarations (the `enum` itself)

`camelCase`:
  - Compile-time unknown variables
  - Everything not previously or to be described next

#### Abbreviations:
- `length` to `len`
- `width` and `height` should always be abbreviated to `W` and `H`, unless:
  - It's a plural, in which case it should be kept as a plural, with no abbreviation.
  
  Keep it uppercase, unless:
  - It's the first or only part of the name
  - If this is true, uppercase it

#### Special cases:
- `ID`, `IID`, and `UID` should be written on CAPS, unless:
  - They are the only or first components to the name
  - Every previous part of the name is an initial
  - If either of these are true, it must be lowercased

- When `it` refers to "iterator", it should be written as as `It`, unless:
  - It's the only or first component to the name
  - Every previous part of the name is an initial
  - If either of these are true, it must be lowercased

- When a variable is made to cast signing or size, append what changed `_{changes}` to it
  - `_s` -> signed 
  - `_u` -> unsigned 
  - `_u16` -> unsigned and 16 bit

- Compile-time unknown const bools must be posed as questions (Is, Has, Did, Was).

### Order
  1) trivial-types, then non-trivial once all trivials are defined
  3) data type size, from lesser to greater. (bool -> int8 -> int16, etc.). add an empty line when type changes. follow this as long as it introduces the need for workarounds
  4) name length. if same name length, alphabetical comes in.
- Signeds go before unsigneds.
- Tops go before bottoms
- Horizontals go before verticals

Example:
```cpp
bool a = true;
bool b = true;
bool c = true;

int32_t d = 0xf00

std::string e = "hi"

std::vector<aStruct> x;
std::vector<aStruct> xab;
std::vector<aStruct> xaz;
std::vector<aStruct> xaaa;
```

