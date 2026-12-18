// 例程：MATRIXMULEW 矩阵运算（手册 矩阵运算表）。
// 验证内容：矩阵对应元素相乘。
// 预期结果：结果按行是 5,12,21,32。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"c00", 5},   // 期望 c00 = 5。
            {"c01", 12},   // 期望 c01 = 12。
            {"c10", 21},   // 期望 c10 = 21。
            {"c11", 32},   // 期望 c11 = 32。
        },                          // 期望的变量值。
        "MATRIXMULEW 矩阵运算");                // 测试标题。
}
