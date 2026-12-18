// 例程：SQUARE 数值函数（手册 数值函数表）。
// 验证内容：返回 x × x。 测试调用 SQUARE(-4)。
// 预期结果：value = 16。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"value", 16, 1e-12},   // 期望 value = 16。
        },                          // 期望的变量值。
        "SQUARE 数值函数");                // 测试标题。
}
