// 例程：MATRIXDIV 矩阵运算（手册 矩阵运算表）。
// 验证内容：矩阵右除，即 A × inv(B)。
// 预期结果：结果按行是 1,1,3,2。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"c00", 1},   // 期望 c00 = 1。
            {"c01", 1},   // 期望 c01 = 1。
            {"c10", 3},   // 期望 c10 = 3。
            {"c11", 2},   // 期望 c11 = 2。
        },                          // 期望的变量值。
        "MATRIXDIV 矩阵运算");                // 测试标题。
}
