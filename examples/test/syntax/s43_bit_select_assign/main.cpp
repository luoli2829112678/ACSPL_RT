// 例程：用户整数选位和位赋值（手册 syntax-43）。
// 验证内容：数字、命名常量和括号表达式作为位选择器，写位时非零值视作 1。
// 预期结果：位 3 和位 5 被置位得到 40；写非零值只置位，不改变其余位。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"word", 40},   // 期望 word = 40。
            {"selected", 1},   // 期望 selected = 1。
            {"bit5", 1},   // 期望 bit5 = 1。
            {"forcedWord", 1},   // 期望 forcedWord = 1。
        },                          // 期望的变量值。
        "用户整数选位和位赋值");                // 测试标题。
}
