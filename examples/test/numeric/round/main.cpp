// 例程：ROUND 数值函数（手册 数值函数表）。
// 验证内容：舍入至最近整数，半值远离零。 测试调用 ROUND(-2.5)。
// 预期结果：value = -3。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"value", -3, 1e-12},   // 期望 value = -3。
        },                          // 期望的变量值。
        "ROUND 数值函数");                // 测试标题。
}
