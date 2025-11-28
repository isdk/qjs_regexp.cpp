# QuickRegExp

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)
[![Standard](https://img.shields.io/badge/C%2B%2B-11-blue.svg)](https://en.wikipedia.org/wiki/C%2B%2B11)

A modern, header-only C++ wrapper for the **QuickJS** regular expression engine (`libregexp`).

**QuickRegExp** brings full ECMAScript 2023+ regex support to C++, enabling features that `std::regex` lacks, such as **Lookbehind**, **Named Capture Groups**, and **Unicode Property Escapes**, while providing robust safety mechanisms like Stack Overflow Protection and Timeouts.

## 🚀 Features

* **Modern Syntax**: Full support for ES2023 features (`(?<=...)`, `(?<name>...)`, `\p{Emoji}`).
* **Unicode Correct**: Handles UTF-8 strings correctly by processing them as UTF-16 internally (fixing issues with multi-byte characters).
* **Safety First**:
  * 🛡️ **Stack Overflow Protection**: Prevents crashes from deeply nested regexes.
  * ⏱️ **Timeout Control**: Prevents ReDoS (Regular Expression Denial of Service) attacks.
* **Zero Dependency**: Header-only C++ wrapper (requires QuickJS C files).
* **Easy Integration**: Single header file `quick_regexp.hpp`.

## 📦 Installation

1. Copy `src/quick_regexp.hpp` to your project's include directory.
2. Download the required C files from [QuickJS](https://github.com/bellard/quickjs) (or use the `vendor/` folder provided here) and add them to your build system:
    * `libregexp.c`, `libregexp.h`
    * `libunicode.c`, `libunicode.h`
    * `cutils.c`, `cutils.h`

## 🛠 Usage

### Basic Matching

In **one** `.cpp` file, define the implementation:

```cpp
#define QUICK_REGEXP_IMPLEMENTATION
#include "quick_regexp.hpp"
```

In your code:

```cpp
#define QUICK_REGEXP_IMPLEMENTATION
#include "quick_regexp.hpp"
#include <iostream>

int main() {
    // Supports Lookbehind (?<=...) which std::regex lacks
    qjs::RegExp re("(?<=USD)\\d+");

    auto res = re.exec("Price: USD100");

    if (res) {
        std::cout << "Price: " << res.match << std::endl; // "100"
        std::cout << "Index: " << res.index << std::endl; // 10
    }
    return 0;
}
```

### Named Groups & Replacement

```cpp
qjs::RegExp re("(?<y>\\d{4})-(?<m>\\d{2})");
auto res = re.exec("Date: 2023-11");

// Access by name
std::cout << "Year: " << res.group("y") << std::endl;

// Replace with callback
std::string out = re.replace("2023-11", [](const qjs::MatchResult& m) {
    return m.group("m") + "/" + m.group("y");
});
// out: "11/2023"
```

### Unicode Property Escapes

```cpp
// Match all Emoji characters
qjs::RegExp re(u8"\\p{Emoji_Presentation}+");
auto res = re.exec(u8"Hello 🌍!");
// res.match == "🌍"
```

### Security: Timeout & Stack Limit

```cpp
qjs::RegExp re("(a+)+$"); // Potentially dangerous regex
re.setTimeout(100);       // 100ms timeout
re.setStackLimit(1024);   // Limit stack usage to 1KB

auto res = re.exec("aaaaaaaaaaaaaaaaaaaaaaaaaaaaa!");
if (!res.success) {
    // Execution interrupted cleanly
}
```

## 🏗 Build & Test

To run the included test suite:

```bash
# 1. Ensure QuickJS sources are in vendor/quickjs
# 2. Build and run
make test
```

## 🆚 Comparison

| Feature | `std::regex` | `boost::regex` | **QuickRegExp** |
| :--- | :--- | :--- | :--- |
| **Standard** | C++11 | Boost | C++11 |
| **Lookbehind** | ❌ No | ✅ Yes | ✅ **Yes** |
| **Named Groups** | ❌ No | ✅ Yes | ✅ **Yes** |
| **Unicode Props** | ❌ No | ✅ Yes | ✅ **Yes** (\p{Emoji}) |
| **ReDoS Protection** | ❌ No | ❌ No | ✅ **Yes** (Timeout) |
| **Integration** | Built-in | Heavy Lib | Header + 3 C files |

## 📄 License

This project is licensed under the **MIT License** - see the [LICENSE](LICENSE) file for details.

The underlying QuickJS engine is also MIT licensed (Copyright (c) 2017-2021 Fabrice Bellard & Charlie Gordon).
