# QuickRegExp

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)
[![Standard](https://img.shields.io/badge/C%2B%2B-11-blue.svg)](https://en.wikipedia.org/wiki/C%2B%2B11)

A modern, header-only C++11 wrapper for the **QuickJS** regular expression engine (`libregexp`).

**QuickRegExp** brings full **ECMAScript 2023+** regex support to C++, enabling features that `std::regex` lacks, such as **Lookbehind**, **Named Capture Groups**, and **Unicode Property Escapes**, while providing robust safety mechanisms and C++ STL-style iterators.

> **Note**: This library is fully compatible with the community-maintained **[quickjs-ng](https://github.com/quickjs-ng/quickjs)**, which is recommended for better performance and standards compliance.

## 🚀 Features

* **Modern Syntax**: Full support for ES2023 features (`(?<=...)`, `(?<name>...)`, `\p{Emoji}`).
* **STL Integration**:
  * **Lazy Iteration**: Range-based for loops `for(auto m : re.global(s))` (zero-allocation until dereference).
  * **Eager Matching**: `matchAll()` returns a standard `std::vector`.
* **Unicode Correct**: Handles UTF-8 strings correctly by processing them as UTF-16 internally.
* **Safety First**:
  * 🛡️ **Stack Overflow Protection**: Prevents crashes from deeply nested regexes.
  * ⏱️ **Timeout Control**: Prevents ReDoS (Regular Expression Denial of Service) attacks.
* **Zero Dependency**: Header-only C++ wrapper (requires QuickJS C files).

## 📦 Installation

1. Copy `src/quick_regexp.hpp` to your project's include directory.
2. Obtain the required C files from [QuickJS](https://github.com/bellard/quickjs) or [quickjs-ng](https://github.com/quickjs-ng/quickjs) and add them to your build system:
    * `libregexp.c`, `libregexp.h`
    * `libunicode.c`, `libunicode.h`
    * `cutils.c`, `cutils.h`

## 🛠 Usage

### Setup

In **one** `.cpp` file (e.g., `main.cpp` or a dedicated `regex_impl.cpp`), define the implementation:

```cpp
#define QUICK_REGEXP_IMPLEMENTATION
#include "quick_regexp.hpp"
```

In other files, just include the header:

```cpp
#include "quick_regexp.hpp"
```

### 1. Basic Matching

```cpp
qjs::RegExp re("(?<=USD)\\d+"); // Lookbehind support
auto res = re.exec("Price: USD100");

if (res) {
    std::cout << "Price: " << res.match << std::endl; // "100"
    std::cout << "Index: " << res.index << std::endl; // 10
}
```

### 2. Lazy Iteration (Recommended)

Use C++11 range-based for loops to iterate over matches efficiently. This is **lazy evaluation**: it finds the next match only when the loop advances.

```cpp
qjs::RegExp re(u8"\\p{Emoji}"); // Match all Emojis
std::string text = u8"Hello 🌍, I love 🍕!";

// Equivalent to JS: for (const m of text.matchAll(/.../g))
for (const auto& m : re.global(text)) {
    std::cout << "Found: " << m.match << " at " << m.index << std::endl;
}
// Output:
// Found: 🌍 at 6
// Found: 🍕 at 17
```

### 3. Eager Matching (matchAll)

If you need all matches in a `std::vector` at once:

```cpp
qjs::RegExp re("\\d+");
auto results = re.matchAll("10, 20, 30");

std::cout << "Count: " << results.size() << std::endl; // 3
std::cout << "Second match: " << results[1].match << std::endl; // "20"
```

### 4. Named Groups & Replacement

```cpp
qjs::RegExp re("(?<y>\\d{4})-(?<m>\\d{2})");

// Replacement with callback
std::string out = re.replace("Date: 2023-11", [](const qjs::MatchResult& m) {
    // Access by name
    return m.group("m") + "/" + m.group("y");
});
// out: "Date: 11/2023"
```

### 5. Security: Timeout & Stack Limit

```cpp
qjs::RegExp re("(a+)+$"); // Potentially dangerous regex
re.setTimeout(100);       // 100ms timeout
re.setStackLimit(1024);   // Limit stack usage to 1KB

auto res = re.exec("aaaaaaaaaaaaaaaaaaaaaaaaaaaaa!");
if (!res.success) {
    // Execution interrupted cleanly (Timeout or Stack Overflow)
}
```

## 💻 Development Environment (VS Code)

If you are using VS Code with **Clang-Tidy**, you might see "file not found" errors even if compilation works. Add this to your `.vscode/settings.json`:

```json
{
    "C_Cpp.codeAnalysis.clangTidy.enabled": true,
    "C_Cpp.codeAnalysis.clangTidy.args": [
        "-I${workspaceFolder}/src",
        "-I${workspaceFolder}/vendor/quickjs",
        "-DQUICK_REGEXP_IMPLEMENTATION",
        "-DCONFIG_VERSION=\"2024-01-01\""
    ]
}
```

## 🏗 Build & Test

To run the included test suite (requires `make` and `g++`):

```bash
# 1. Ensure QuickJS sources are in vendor/quickjs
# 2. Build and run
make test
```

## 🆚 Comparison

| Feature | `std::regex` | `boost::regex` | **QuickRegExp** |
| :--- | :--- | :--- | :--- |
| **Standard** | C++11 | Boost | C++11 |
| **Syntax** | Old (ES3 era) | Perl/PCRE | **Modern ES2023** |
| **Lookbehind** | ❌ No | ✅ Yes | ✅ **Yes** |
| **Named Groups** | ❌ No | ✅ Yes | ✅ **Yes** |
| **Iterators** | `sregex_iterator` | `regex_iterator` | **`re.global()`** |
| **ReDoS Protection** | ❌ No | ❌ No | ✅ **Yes** (Timeout) |
| **Integration** | Built-in | Heavy Lib | Header + 3 C files |

## 📄 License

This project is licensed under the **MIT License** - see the [LICENSE](LICENSE) file for details.

The underlying QuickJS engine is also MIT licensed (Copyright (c) 2017-2021 Fabrice Bellard & Charlie Gordon).
