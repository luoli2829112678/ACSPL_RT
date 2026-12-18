// 例程：MATRIXADD 矩阵运算（手册 矩阵运算表）。
// 验证内容：矩阵逐元素相加。
// 预期结果：结果按行是 6,8,10,12。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"c00", 6},   // 期望 c00 = 6。
            {"c01", 8},   // 期望 c01 = 8。
            {"c10", 10},   // 期望 c10 = 10。
            {"c11", 12},   // 期望 c11 = 12。
        },                          // 期望的变量值。
        "MATRIXADD 矩阵运算");                // 测试标题。
}
