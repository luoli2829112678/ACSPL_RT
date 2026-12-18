// 例程：MATRIXMUL 矩阵运算（手册 矩阵运算表）。
// 验证内容：矩阵乘积。
// 预期结果：结果按行是 19,22,43,50。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"c00", 19},   // 期望 c00 = 19。
            {"c01", 22},   // 期望 c01 = 22。
            {"c10", 43},   // 期望 c10 = 43。
            {"c11", 50},   // 期望 c11 = 50。
        },                          // 期望的变量值。
        "MATRIXMUL 矩阵运算");                // 测试标题。
}
