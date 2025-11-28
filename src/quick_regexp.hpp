/**
 * @file quick_regexp.hpp
 * @brief A product-grade, header-only C++11 wrapper for the QuickJS regular expression engine (libregexp).
 * @version 3.2
 *
 * Features:
 * - **Modern JS Syntax**: Full support for ES2020+ features (Lookbehind, Named Groups, Unicode Property Escapes).
 * - **Safe**: Built-in protection against Stack Overflow and ReDoS (Timeout).
 * - **Unicode Correct**: Handles UTF-8 input correctly by converting to UTF-16 internally (required for proper JS regex behavior).
 * - **Header-only**: Easy integration.
 *
 * Dependencies:
 * - QuickJS source files: libregexp.c, libregexp.h, libunicode.c, libunicode.h, cutils.c, cutils.h
 *
 * Usage:
 * 1. In ONE .cpp file, define the implementation macro before including:
 *      #define QUICK_REGEXP_IMPLEMENTATION
 *      #include "quick_regexp.hpp"
 *
 * 2. In other .cpp files, just include:
 *      #include "quick_regexp.hpp"
 *
 * @note This wrapper assumes the input `std::string` is valid UTF-8.
 */

#ifndef QUICK_REGEXP_HPP
#define QUICK_REGEXP_HPP

#include <string>
#include <vector>
#include <map>
#include <stdexcept>
#include <chrono>
#include <cstring>
#include <cstdint>
#include <algorithm>
#include <memory>

// Include raw QuickJS headers.
// Ensure these files are in your include path.
extern "C" {
    #include "libregexp.h"
}

namespace qjs {

// ============================================================
// Configuration & Constants
// ============================================================

/**
 * @brief Regex Compilation Flags
 * Corresponds to JavaScript flags (e.g., /pattern/gimsuy).
 */
enum Flag : int {
    Global      = LRE_FLAG_GLOBAL,      ///< 'g': Global match (handled manually in replace/matchAll)
    IgnoreCase  = LRE_FLAG_IGNORECASE,  ///< 'i': Case-insensitive
    Multiline   = LRE_FLAG_MULTILINE,   ///< 'm': ^ and $ match start/end of line
    DotAll      = LRE_FLAG_DOTALL,      ///< 's': Dot (.) matches newlines
    Unicode     = LRE_FLAG_UNICODE,     ///< 'u': Enable Unicode features (surrogates, property escapes)
    Sticky      = LRE_FLAG_STICKY,      ///< 'y': Match only from the index
    NamedGroups = LRE_FLAG_NAMED_GROUPS ///< Enable (?<name>...) support
};

/**
 * @brief Execution Context passed to C callbacks.
 * Used to track time and stack usage during regex execution.
 */
struct ExecContext {
    // Timeout Control
    std::chrono::time_point<std::chrono::steady_clock> start_time;
    int64_t timeout_ms = -1; ///< -1 means unlimited

    // Stack Protection
    const uint8_t* stack_top = nullptr; ///< Records the stack pointer at the beginning of execution
    size_t max_stack_size = 1024 * 512; ///< Default limit: 512KB
};

// ============================================================
// Internal Utilities
// ============================================================

/**
 * @brief Utilities for UTF-8 <-> UTF-16 conversion.
 * @details
 * Libregexp works best in 16-bit mode (LRE_BOOL_UTF16) for modern JS features like \p{Emoji}.
 * Since C++ std::string is typically UTF-8, we must convert back and forth.
 */
class UnicodeUtils {
public:
    /**
     * @brief Convert UTF-8 string to UTF-16 vector.
     * Handles basic BMP and surrogate pairs for Emoji/Astral planes.
     */
    static std::vector<uint16_t> toUTF16(const std::string& utf8) {
        std::vector<uint16_t> utf16;
        utf16.reserve(utf8.length()); // Pessimistic reservation

        size_t i = 0;
        while (i < utf8.length()) {
            uint32_t cp = 0;
            unsigned char c = utf8[i];

            // Decode UTF-8
            if (c < 0x80) { cp = c; i += 1; }
            else if ((c & 0xE0) == 0xC0) { cp = ((c & 0x1F) << 6) | (utf8[i+1] & 0x3F); i += 2; }
            else if ((c & 0xF0) == 0xE0) { cp = ((c & 0x0F) << 12) | ((utf8[i+1] & 0x3F) << 6) | (utf8[i+2] & 0x3F); i += 3; }
            else if ((c & 0xF8) == 0xF0) { cp = ((c & 0x07) << 18) | ((utf8[i+1] & 0x3F) << 12) | ((utf8[i+2] & 0x3F) << 6) | (utf8[i+3] & 0x3F); i += 4; }
            else { i += 1; } // Invalid sequence, skip byte

            // Encode UTF-16
            if (cp <= 0xFFFF) {
                utf16.push_back(static_cast<uint16_t>(cp));
            } else {
                // Surrogate pair
                cp -= 0x10000;
                utf16.push_back(static_cast<uint16_t>((cp >> 10) + 0xD800));
                utf16.push_back(static_cast<uint16_t>((cp & 0x3FF) + 0xDC00));
            }
        }
        return utf16;
    }

    /**
     * @brief Convert UTF-16 buffer back to UTF-8 string.
     */
    static std::string toUTF8(const uint16_t* buf, size_t len) {
        std::string res;
        res.reserve(len * 1.5); // Heuristic
        for (size_t i = 0; i < len; ++i) {
            uint32_t cp = buf[i];
            // Check surrogate pair
            if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < len) {
                uint32_t low = buf[i+1];
                if (low >= 0xDC00 && low <= 0xDFFF) {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    i++;
                }
            }
            // Encode UTF-8
            if (cp < 0x80) res.push_back(static_cast<char>(cp));
            else if (cp < 0x800) { res.push_back(static_cast<char>(0xC0 | (cp >> 6))); res.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
            else if (cp < 0x10000) { res.push_back(static_cast<char>(0xE0 | (cp >> 12))); res.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); res.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
            else { res.push_back(static_cast<char>(0xF0 | (cp >> 18))); res.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F))); res.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); res.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
        }
        return res;
    }

    /**
     * @brief Map a UTF-16 index back to a UTF-8 byte index.
     * @details libregexp returns offsets based on the UTF-16 buffer (uint16_t array index).
     * We need to calculate which byte in the original std::string corresponds to that unit.
     */
    static size_t utf16IdxToUtf8Idx(const std::string& utf8, size_t u16_idx) {
        size_t u8_pos = 0;
        size_t u16_curr = 0;
        size_t u8_len = utf8.length();

        while (u8_pos < u8_len && u16_curr < u16_idx) {
            unsigned char c = utf8[u8_pos];
            size_t char_len = 1;
            if ((c & 0xE0) == 0xC0) char_len = 2;
            else if ((c & 0xF0) == 0xE0) char_len = 3;
            else if ((c & 0xF8) == 0xF0) char_len = 4;

            // A 4-byte UTF-8 char takes 2 UTF-16 units (surrogate pair). Others take 1.
            if (char_len == 4) u16_curr += 2;
            else u16_curr += 1;

            u8_pos += char_len;
        }
        return u8_pos;
    }
};

// ============================================================
// Classes
// ============================================================

/**
 * @brief Holds the result of a regex execution.
 */
class MatchResult {
public:
    bool success = false;
    size_t index = 0;                  ///< Byte offset in the original UTF-8 string
    std::string match;                 ///< Full match (Group 0)
    std::vector<std::string> captures; ///< Indexed captures (Group 1, 2...)
    std::map<std::string, std::string> named_captures; ///< Named captures (?<name>...)

    /// Access group by index (1-based for capture groups, 0 for full match)
    std::string group(size_t idx) const {
        if (idx == 0) return match;
        if (idx - 1 < captures.size()) return captures[idx - 1];
        return "";
    }

    /// Access group by name
    std::string group(const std::string& name) const {
        auto it = named_captures.find(name);
        return (it != named_captures.end()) ? it->second : "";
    }

    /// Truthy evaluation
    operator bool() const { return success; }
};

/**
 * @brief The main Regular Expression class.
 * Wraps lre_compile and lre_exec with RAII and C++ conveniences.
 */
class RegExp {
private:
    uint8_t* bytecode = nullptr;
    int capture_count = 0;
    int flags = 0;
    std::map<std::string, int> group_names;

    // Safety Limits
    int64_t timeout_ms = -1;
    size_t stack_limit = 512 * 1024; // 512KB

public:
    // -------------------------------------------------
    // Lifecycle
    // -------------------------------------------------

    /**
     * @brief Compile a regex pattern.
     * @param pattern The regex pattern (UTF-8).
     * @param flagStr JS-style flags, e.g., "giu".
     * @throws std::runtime_error if compilation fails (syntax error, stack overflow).
     */
    RegExp(const std::string& pattern, const std::string& flagStr = "") {
        init(pattern, parseFlags(flagStr));
    }

    /**
     * @brief Compile with bitmask flags.
     */
    RegExp(const std::string& pattern, int flagMask) {
        init(pattern, flagMask);
    }

    RegExp(RegExp&& other) noexcept { moveFrom(std::move(other)); }

    RegExp& operator=(RegExp&& other) noexcept {
        if (this != &other) { cleanup(); moveFrom(std::move(other)); }
        return *this;
    }

    ~RegExp() { cleanup(); }

    // No copying (bytecode is a raw pointer)
    RegExp(const RegExp&) = delete;
    RegExp& operator=(const RegExp&) = delete;

    // -------------------------------------------------
    // Configuration
    // -------------------------------------------------

    /**
     * @brief Set execution timeout.
     * @param ms Milliseconds. -1 to disable.
     */
    void setTimeout(int64_t ms) { timeout_ms = ms; }

    /**
     * @brief Set stack usage limit to prevent Stack Overflow crashes.
     * @param bytes Limit in bytes (e.g., 512*1024).
     */
    void setStackLimit(size_t bytes) { stack_limit = bytes; }

    // -------------------------------------------------
    // Core Operations
    // -------------------------------------------------

    /**
     * @brief Execute the regex on a string.
     * @param input The UTF-8 input string.
     * @param start_byte_offset Byte offset to start searching from.
     * @return MatchResult
     */
    MatchResult exec(const std::string& input, size_t start_byte_offset = 0) const {
        MatchResult result;
        if (!bytecode) return result;

        // 1. Convert Input to UTF-16 (Required for correct Unicode Property handling)
        auto utf16_input = UnicodeUtils::toUTF16(input);

        // 2. Calculate Start Index in UTF-16 domain
        int cindex = 0;
        if (start_byte_offset > 0) {
             if (start_byte_offset >= input.length()) {
                 cindex = static_cast<int>(utf16_input.size());
             } else {
                 // Optimization point: We could optimize this loop
                 cindex = static_cast<int>(UnicodeUtils::toUTF16(input.substr(0, start_byte_offset)).size());
             }
        }

        // 3. Prepare Context for callbacks
        ExecContext ctx;
        ctx.timeout_ms = timeout_ms;
        ctx.start_time = std::chrono::steady_clock::now();
        ctx.max_stack_size = stack_limit;
        int stack_dummy;
        ctx.stack_top = reinterpret_cast<const uint8_t*>(&stack_dummy); // Capture stack ptr

        // 4. Output buffer for captures
        std::vector<const uint8_t*> captures_ptr(capture_count * 2, nullptr);

        // 5. Execute Low-level API
        // cbuf_type = 1 means the buffer is UTF-16 (2 bytes per char)
        int ret = lre_exec(
            const_cast<uint8_t**>(captures_ptr.data()),
            bytecode,
            reinterpret_cast<const uint8_t*>(utf16_input.data()),
            cindex,
            static_cast<int>(utf16_input.size()),
            1, // UTF-16 Mode
            &ctx
        );

        if (ret == 1) {
            result.success = true;

            // Helper: Convert captured UTF-16 slice back to std::string (UTF-8)
            auto extractStr = [&](const uint8_t* s, const uint8_t* e) -> std::string {
                if (!s || !e || s >= e) return "";
                const uint16_t* u16_s = reinterpret_cast<const uint16_t*>(s);
                size_t len = (reinterpret_cast<const uint16_t*>(e) - u16_s);
                return UnicodeUtils::toUTF8(u16_s, len);
            };

            // Fill full match
            result.match = extractStr(captures_ptr[0], captures_ptr[1]);

            // Map UTF-16 offset back to UTF-8 byte offset
            size_t u16_match_start = (reinterpret_cast<const uint16_t*>(captures_ptr[0]) - utf16_input.data());
            result.index = UnicodeUtils::utf16IdxToUtf8Idx(input, u16_match_start);

            // Fill capture groups
            for (int i = 1; i < capture_count; ++i) {
                result.captures.push_back(extractStr(captures_ptr[2*i], captures_ptr[2*i+1]));
            }

            // Fill named groups
            for (const auto& kv : group_names) {
                if (kv.second > 0 && kv.second < capture_count) {
                    result.named_captures[kv.first] = result.captures[kv.second - 1];
                }
            }
        }
        return result;
    }

    /**
     * @brief Replace occurrences in string (Simple).
     */
    std::string replace(const std::string& input, const std::string& replacement) const {
        return replace(input, [&](const MatchResult&) { return replacement; });
    }

    /**
     * @brief Replace occurrences (Overload to prevent template ambiguity).
     */
    std::string replace(const std::string& input, const char* replacement) const {
        return replace(input, std::string(replacement));
    }

    /**
     * @brief Replace occurrences using a callback function.
     * @tparam Func A function with signature: std::string(const MatchResult&)
     */
    template <typename Func>
    std::string replace(const std::string& input, Func callback) const {
        std::string result;
        size_t last_byte_pos = 0;
        size_t search_byte_pos = 0;
        bool is_global = (flags & Global);

        while (search_byte_pos <= input.length()) {
            auto res = exec(input, search_byte_pos);
            if (!res.success) break;

            // Append pre-match
            result.append(input, last_byte_pos, res.index - last_byte_pos);
            // Append replacement
            result.append(callback(res));

            // Advance
            last_byte_pos = res.index + res.match.length();

            // Prevent infinite loop on zero-width assertions (e.g. /^/)
            if (res.match.length() == 0) {
                search_byte_pos = res.index + 1;
            } else {
                search_byte_pos = res.index + res.match.length();
            }

            if (!is_global) break;
        }
        // Append suffix
        result.append(input, last_byte_pos, std::string::npos);
        return result;
    }

    /**
     * @brief Find all non-overlapping matches (Global search).
     * Similar to JS [...str.matchAll(re)]
     *
     * @param input The UTF-8 input string.
     * @return std::vector<MatchResult> All matches found.
     */
    std::vector<MatchResult> matchAll(const std::string& input) const {
        std::vector<MatchResult> results;
        size_t pos = 0;
        size_t len = input.length();

        while (pos <= len) {
            MatchResult res = exec(input, pos);
            if (!res.success) break;

            results.push_back(res);

            // Update position logic (mimic JS global loop)
            if (res.match.empty()) {
                // Prevent infinite loop on zero-width match
                pos = res.index + 1;
            } else {
                pos = res.index + res.match.length();
            }

            // Note: In JS, /g flag is stateful. Here we manually loop,
            // effectively forcing 'global' behavior regardless of the flag.
        }
        return results;
    }

    // ============================================================
    // Iterator Support (Lazy Evaluation)
    // ============================================================

    /**
     * @brief A standard C++ Input Iterator for iterating over regex matches.
     * Allows using the library with STL algorithms and range-based for loops.
     */
    class Iterator {
    public:
        // Standard Iterator Traits (Required for STL compatibility)
        using iterator_category = std::forward_iterator_tag;
        using value_type        = MatchResult;
        using difference_type   = std::ptrdiff_t;
        using pointer           = const MatchResult*;
        using reference         = const MatchResult&;

    private:
        const RegExp* regex_;   // Pointer to the parent regex object
        std::string input_;     // Copy of the input string (keeps iterator valid)
        size_t pos_;            // Current scan position
        MatchResult current_;   // Current match result
        bool is_end_;           // Flag to indicate end of sequence

    public:
        // Default constructor (creates an End Iterator)
        Iterator() : regex_(nullptr), pos_(0), is_end_(true) {}

        // Constructor for starting iteration
        Iterator(const RegExp* re, std::string text)
            : regex_(re), input_(std::move(text)), pos_(0), is_end_(false) {
            next(); // Find the first match immediately
        }

        // Pre-increment (++it)
        Iterator& operator++() {
            if (!is_end_) {
                // Advance position logic (similar to matchAll)
                if (current_.match.empty()) {
                    pos_ = current_.index + 1; // Advance 1 byte on empty match
                } else {
                    pos_ = current_.index + current_.match.length();
                }
                next(); // Find next match
            }
            return *this;
        }

        // Post-increment (it++)
        Iterator operator++(int) {
            Iterator temp = *this;
            ++(*this);
            return temp;
        }

        // Dereference operators
        reference operator*() const { return current_; }
        pointer operator->() const { return &current_; }

        // Equality operators
        bool operator==(const Iterator& other) const {
            if (is_end_ && other.is_end_) return true;
            return is_end_ == other.is_end_ && pos_ == other.pos_ && regex_ == other.regex_;
        }
        bool operator!=(const Iterator& other) const { return !(*this == other); }

    private:
        // Core logic to find the next match
        void next() {
            // Boundary check
            if (pos_ > input_.length()) {
                is_end_ = true;
                return;
            }

            // Execute regex
            current_ = regex_->exec(input_, pos_);

            // If no match found, mark as end
            if (!current_.success) {
                is_end_ = true;
            }
        }
    };

    // --- Helper for Range-based For Loop ---

    /**
     * @brief Helper struct to enable `for(auto m : re.global(str))` syntax.
     */
    struct IterableWrapper {
        const RegExp* re;
        std::string str;

        Iterator begin() { return Iterator(re, str); }
        Iterator end() { return Iterator(); }
    };

    /**
     * @brief Returns a lazy iterable object.
     *
     * Usage:
     * for (const auto& match : re.global(text)) {
     *     cout << match.match << endl;
     * }
     *
     * @param input The UTF-8 input string.
     * @return IterableWrapper An object compatible with range-based for loops.
     */
    IterableWrapper global(const std::string& input) const {
        return { this, input };
    }
private:
    void init(const std::string& pattern, int flagMask) {
        // Always enable Unicode and Named Groups for modern behavior
        flags = flagMask | NamedGroups | Unicode;

        // IMPORTANT: Provide context even during compilation
        // This catches Stack Overflow during the parsing of deeply nested regexes.
        ExecContext ctx;
        ctx.timeout_ms = -1;
        ctx.max_stack_size = stack_limit;
        ctx.start_time = std::chrono::steady_clock::now();
        int stack_dummy;
        ctx.stack_top = reinterpret_cast<const uint8_t*>(&stack_dummy);

        char error_msg[128];
        int len = static_cast<int>(pattern.length());

        bytecode = lre_compile(
            &len, error_msg, sizeof(error_msg),
            pattern.c_str(), pattern.length(),
            flags,
            &ctx // Pass context!
        );

        if (!bytecode) {
            throw std::runtime_error("RegExp Compile Error: " + std::string(error_msg));
        }

        capture_count = lre_get_capture_count(bytecode);
        parseGroupNames();
    }

    void cleanup() {
        if (bytecode) {
            // Forward declare the helper defined in IMPLEMENTATION
            extern void qjs_free_bytecode(void* ptr);
            qjs_free_bytecode(bytecode);
            bytecode = nullptr;
        }
    }

    void moveFrom(RegExp&& other) {
        bytecode = other.bytecode;
        capture_count = other.capture_count;
        flags = other.flags;
        group_names = std::move(other.group_names);
        timeout_ms = other.timeout_ms;
        stack_limit = other.stack_limit;

        other.bytecode = nullptr;
    }

    void parseGroupNames() {
        const char* names = lre_get_groupnames(bytecode);
        if (!names) return;
        int idx = 1;
        while (*names) {
            std::string name(names);
            if (!name.empty()) group_names[name] = idx;
            names += name.length() + 1;
            idx++;
        }
    }

    static int parseFlags(const std::string& f) {
        int mask = 0;
        for (char c : f) {
            switch(c) {
                case 'g': mask |= Global; break;
                case 'i': mask |= IgnoreCase; break;
                case 'm': mask |= Multiline; break;
                case 's': mask |= DotAll; break;
                case 'y': mask |= Sticky; break;
            }
        }
        return mask;
    }
};

} // namespace qjs

#endif // QUICK_REGEXP_HPP

// ============================================================
// IMPLEMENTATION SECTION
// ============================================================

#ifdef QUICK_REGEXP_IMPLEMENTATION

#include <cstdio> // For debugging prints (optional)

extern "C" {

    // 1. Memory Allocation Wrapper
    void *lre_realloc(void *opaque, void *ptr, size_t size) {
        (void)opaque; // Unused
        if (size == 0) {
            free(ptr);
            return NULL;
        }
        return realloc(ptr, size);
    }

    // 2. Stack Overflow Protection
    // Called by libregexp to check if we should abort due to excessive stack/memory usage.
    bool lre_check_stack_overflow(void *opaque, size_t alloca_size) {
        auto* ctx = static_cast<qjs::ExecContext*>(opaque);
        if (!ctx) return false;

        int stack_dummy;
        const uint8_t* current_top = reinterpret_cast<const uint8_t*>(&stack_dummy);

        // Estimate stack usage by pointer distance
        size_t stack_usage = (ctx->stack_top > current_top)
                           ? (ctx->stack_top - current_top)
                           : (current_top - ctx->stack_top);

        size_t total_usage = stack_usage + alloca_size;

        if (total_usage > ctx->max_stack_size) {
            // Uncomment for debugging:
            // printf("[QuickRegExp] Stack Overflow: %zu > %zu\n", total_usage, ctx->max_stack_size);
            return true; // Abort execution
        }
        return false;
    }

    // 3. Timeout Protection
    // Called periodically during matching loops.
    int lre_check_timeout(void *opaque) {
        auto* ctx = static_cast<qjs::ExecContext*>(opaque);
        if (!ctx || ctx->timeout_ms < 0) return 0;

        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - ctx->start_time).count();

        if (elapsed > ctx->timeout_ms) {
            return 1; // Abort execution
        }
        return 0;
    }
}

namespace qjs {
    // Helper to access free() inside the header logic
    void qjs_free_bytecode(void* ptr) {
        lre_realloc(nullptr, ptr, 0);
    }
}

#endif
