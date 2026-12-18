// 例程：比较与条件组合（手册 syntax-39）。
// 验证内容：比较结果为 0/1，可与按位与组合，也可参与分支。
// 预期结果：脚本无故障执行到 STOP；result = 1，less = 0，equal = 1
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"result", 1},   // 期望 result = 1。
            {"less", 0},   // 期望 less = 0。
            {"equal", 1},   // 期望 equal = 1。
        },                          // 期望的变量值。
        "比较与条件组合");                // 测试标题。
}
