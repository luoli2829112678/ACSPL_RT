// 例程：算术和优先级（手册 syntax-38）。
// 验证内容：算术按优先级计算，除法使用双精度，取模使用 fmod 语义。
// 预期结果：脚本无故障执行到 STOP；x = 2，r = 1.5，half = 2.5
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"x", 2},   // 期望 x = 2。
            {"r", 1.5},   // 期望 r = 1.5。
            {"half", 2.5},   // 期望 half = 2.5。
        },                          // 期望的变量值。
        "算术和优先级");                // 测试标题。
}
