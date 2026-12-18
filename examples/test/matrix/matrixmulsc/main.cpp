// 例程：MATRIXMULSC 矩阵运算（手册 矩阵运算表）。
// 验证内容：矩阵按标量缩放。
// 预期结果：结果按行是 3,6,9,12。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"c00", 3},   // 期望 c00 = 3。
            {"c01", 6},   // 期望 c01 = 6。
            {"c10", 9},   // 期望 c10 = 9。
            {"c11", 12},   // 期望 c11 = 12。
        },                          // 期望的变量值。
        "MATRIXMULSC 矩阵运算");                // 测试标题。
}
