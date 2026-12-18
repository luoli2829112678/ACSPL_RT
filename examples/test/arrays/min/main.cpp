// 例程：MIN 数组最小值（手册 数组函数表）。
// 验证内容：返回一维闭区间内的最小元素。
// 预期结果：脚本无故障执行到 STOP；oneD = 2
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"oneD", 2},   // 期望 oneD = 2。
        },                          // 期望的变量值。
        "MIN 数组最小值");                // 测试标题。
}
