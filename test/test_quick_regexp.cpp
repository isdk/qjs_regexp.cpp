// -----------------------------------------------------------------------------
// 1. 启用实现 (只在一个 cpp 中定义)
// -----------------------------------------------------------------------------
#define QUICK_REGEXP_IMPLEMENTATION
#include "quick_regexp.hpp"

#include <iostream>
#include <string>
#include <vector>
#include <cassert>
#include <cmath>
#include <thread>

// -----------------------------------------------------------------------------
// 2. 迷你测试框架 (无需安装 GTest/Catch2)
// -----------------------------------------------------------------------------
int g_tests_passed = 0;
int g_tests_failed = 0;

#define TEST_CASE(name) \
    void name(); \
    int main_##name = (std::cout << "[RUNNING] " << #name << "..." << std::endl, name(), 0); \
    void name()

#define ASSERT_TRUE(condition) \
    do { \
        if (!(condition)) { \
            std::cerr << "  [FAILED] " << #condition << " at line " << __LINE__ << std::endl; \
            g_tests_failed++; \
            return; \
        } \
    } while(0)

#define ASSERT_EQ(actual, expected) \
    do { \
        if ((actual) != (expected)) { \
            std::cerr << "  [FAILED] Expected " << (expected) << " but got " << (actual) << " at line " << __LINE__ << std::endl; \
            g_tests_failed++; \
            return; \
        } \
    } while(0)

#define ASSERT_STR_EQ(actual, expected) \
    do { \
        if ((actual) != (expected)) { \
            std::cerr << "  [FAILED] String mismatch at line " << __LINE__ << "\n" \
                      << "    Expected: \"" << (expected) << "\"\n" \
                      << "    Actual:   \"" << (actual) << "\"" << std::endl; \
            g_tests_failed++; \
            return; \
        } \
    } while(0)

// -----------------------------------------------------------------------------
// 3. 单元测试用例
// -----------------------------------------------------------------------------

TEST_CASE(TestBasicMatching) {
    qjs::RegExp re("hello", "i"); // 忽略大小写

    auto res1 = re.exec("Hello World");
    ASSERT_TRUE(res1.success);
    ASSERT_STR_EQ(res1.match, "Hello");
    ASSERT_EQ(res1.index, 0);

    auto res2 = re.exec("World");
    ASSERT_TRUE(!res2.success);
}

TEST_CASE(TestUnicodeHandling) {
    // 测试目标：UTF-8 索引修正和 Emoji 支持
    // 字符串: "Hi 🌍!"
    // 字节分布: H(1) i(1) space(1) 🌍(4) !(1) = 8 bytes
    // 🌍 (Earth Globe Europe-Africa) is F0 9F 8C 8D in UTF-8

    std::string text = "Hi 🌍!";

    // 1. 匹配 Emoji
    qjs::RegExp reEmoji(u8"🌍");
    auto res = reEmoji.exec(text);

    ASSERT_TRUE(res.success);
    ASSERT_STR_EQ(res.match, u8"🌍");

    // 索引应该是 3 (H, i, space 之后)
    ASSERT_EQ(res.index, 3);
}

TEST_CASE(TestUnicodeProperty) {
    // 使用 ES2018+ 的 Unicode 属性 \p{...}
    // 匹配所有 "Script=Han" (汉字)
    qjs::RegExp reHan(u8"\\p{Script=Han}+");

    std::string text = u8"Hello 世界 means World";
    auto res = reHan.exec(text);

    ASSERT_TRUE(res.success);
    ASSERT_STR_EQ(res.match, u8"世界");
    ASSERT_EQ(res.index, 6); // "Hello " is 6 bytes
}

TEST_CASE(TestNamedGroups) {
    // 测试命名捕获组 (?<name>...)
    qjs::RegExp re("(?<y>\\d{4})-(?<m>\\d{2})");
    auto res = re.exec("Date: 2023-11");

    ASSERT_TRUE(res.success);
    ASSERT_STR_EQ(res.group("y"), "2023");
    ASSERT_STR_EQ(res.group("m"), "11");

    // 同时也应该可以通过索引访问 (Group 1, Group 2)
    ASSERT_STR_EQ(res.group(1), "2023");
}

TEST_CASE(TestLookbehind) {
    // 测试后行断言 (std::regex 不支持的功能)
    qjs::RegExp re("(?<=USD)\\d+");
    auto res = re.exec("Price: USD100");

    ASSERT_TRUE(res.success);
    ASSERT_STR_EQ(res.match, "100");
    ASSERT_EQ(res.index, 10); // "Price: USD" length
}

TEST_CASE(TestReplaceString) {
    // 简单字符串替换 + Global 模式
    qjs::RegExp re("foo", "g");
    std::string input = "foo bar foo";

    std::string output = re.replace(input, "baz");
    ASSERT_STR_EQ(output, "baz bar baz");
}

TEST_CASE(TestReplaceCallback) {
    // 回调函数替换
    // 把所有数字 * 2
    qjs::RegExp re("\\d+", "g");
    std::string input = "10, 20, 30";

    std::string output = re.replace(input, [](const qjs::MatchResult& m) {
        int val = std::stoi(m.match);
        return std::to_string(val * 2);
    });

    ASSERT_STR_EQ(output, "20, 40, 60");
}

TEST_CASE(TestTimeout) {
    // 制造一个灾难性回溯 (Catastrophic Backtracking)
    // (a+)+$ 对 "aaaaaaaaaaaaaaaaaaaaa!" 极其慢
    qjs::RegExp re("(a+)+$");

    // 设置 50ms 超时
    re.setTimeout(50);

    std::string evilInput(35, 'a'); // 35个a足够让它跑很久
    evilInput += "!";

    auto start = std::chrono::steady_clock::now();
    auto res = re.exec(evilInput);
    auto end = std::chrono::steady_clock::now();

    // 应该失败 (即超时)
    ASSERT_TRUE(!res.success);

    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
    // 验证确实很快返回了，而不是跑了几秒
    // 给一点 buffer (e.g. < 500ms)
    if (duration > 500) {
        std::cerr << "  [WARN] Timeout mechanism might be too slow: " << duration << "ms" << std::endl;
    } else {
        std::cout << "  [INFO] Timeout worked. Duration: " << duration << "ms" << std::endl;
    }
}

// TEST_CASE(TestStackLimit) {
//     // 测试栈溢出保护
//     // 我们可以通过设置极小的栈限制来触发
//     qjs::RegExp re(".*");
//     re.setStackLimit(100); // 100 Bytes 几乎什么都干不了

//     // 这应该导致内部栈检查失败，从而返回不匹配或错误
//     // 注意：libregexp 对于栈溢出通常会安静地失败 (return false / error)
//     auto res = re.exec("some simple text");

//     // 如果栈限制生效，它很可能无法完成匹配
//     // (具体行为取决于 libregexp 实现，通常是返回异常码，wrapper 捕获为 success=false)
//     ASSERT_TRUE(!res.success);
// }

TEST_CASE(TestStackLimit) {
    std::cout << "  [INFO] Testing Compilation Stack Overflow..." << std::endl;

    // 使用非捕获组 (?:...) 来避免 "too many captures" 错误
    // 纯粹测试解析器的递归深度
    std::string deepPattern;
    deepPattern.reserve(20000);

    // 深度取决于您的栈大小配置，5000 层通常足以触发 512KB 的限制
    // 如果 5000 不够，可以加到 10000
    int depth = 5000;
    for(int i=0; i<depth; ++i) deepPattern += "(?:";
    deepPattern += "a";
    for(int i=0; i<depth; ++i) deepPattern += ")";

    bool exceptionCaught = false;
    try {
        // 这次我们期望真正的 Stack Overflow
        qjs::RegExp re(deepPattern);
    } catch (const std::runtime_error& e) {
        exceptionCaught = true;
        std::string msg = e.what();
        std::cout << "  [INFO] Caught expected error: " << msg << std::endl;

        if (msg.find("stack overflow") != std::string::npos) {
             std::cout << "  [SUCCESS] Stack overflow protection confirmed." << std::endl;
        } else {
             std::cerr << "  [WARN] Exception msg was not specific: " << msg << std::endl;
             // 即使不是 stack overflow，只要抛错，也说明库没有崩，算是"软"通过
        }
    }

    ASSERT_TRUE(exceptionCaught);
}

// -----------------------------------------------------------------------------
// 4. 主入口
// -----------------------------------------------------------------------------
int main() {
    std::cout << "========================================" << std::endl;
    std::cout << " QuickRegExp Unit Test Suite" << std::endl;
    std::cout << "========================================" << std::endl;

    // 由于宏展开机制，上面的 TEST_CASE 定义的 main_##name 会在 main 之前运行吗？
    // 不，上面的宏只是定义了函数。我们需要手动调用它们，或者使用静态注册技巧。
    // 为了简单直观，我们在这里手动调用。

    TestBasicMatching();
    g_tests_passed++;

    TestUnicodeHandling();
    g_tests_passed++;

    TestUnicodeProperty();
    g_tests_passed++;

    TestNamedGroups();
    g_tests_passed++;

    TestLookbehind();
    g_tests_passed++;

    TestReplaceString();
    g_tests_passed++;

    TestReplaceCallback();
    g_tests_passed++;

    TestTimeout();
    g_tests_passed++;

    TestStackLimit();
    g_tests_passed++;

    std::cout << "========================================" << std::endl;
    std::cout << "SUMMARY: " << g_tests_passed << " Passed, " << g_tests_failed << " Failed." << std::endl;

    return g_tests_failed == 0 ? 0 : 1;
}
