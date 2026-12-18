// 例程：MATRIX 运算符与执行粒度（手册 syntax-35）。
// 验证内容：单次矩阵运算使用 .* 和 * 标量，同一 RT 周期写回。
// 预期结果：B 的两行分别为 (2,8) 和 (18,32)。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"b00", 2},   // 期望 b00 = 2。
            {"b01", 8},   // 期望 b01 = 8。
            {"b10", 18},   // 期望 b10 = 18。
            {"b11", 32},   // 期望 b11 = 32。
        },                          // 期望的变量值。
        "MATRIX 运算符与执行粒度");                // 测试标题。
}
