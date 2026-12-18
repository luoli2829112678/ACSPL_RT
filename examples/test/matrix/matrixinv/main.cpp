// 例程：MATRIXINV 矩阵运算（手册 矩阵运算表）。
// 验证内容：计算可逆方阵的逆。
// 预期结果：结果按行是 0.5,0,0,0.25。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"c00", 0.5},   // 期望 c00 = 0.5。
            {"c01", 0},   // 期望 c01 = 0。
            {"c10", 0},   // 期望 c10 = 0。
            {"c11", 0.25},   // 期望 c11 = 0.25。
        },                          // 期望的变量值。
        "MATRIXINV 矩阵运算");                // 测试标题。
}
