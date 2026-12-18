// 例程：AVG 数组平均值（手册 数组函数表）。
// 验证内容：对一维和二维数值数组所有元素取平均值。
// 预期结果：一维平均值 3，二维平均值 4。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"oneD", 3},   // 期望 oneD = 3。
            {"twoD", 4},   // 期望 twoD = 4。
        },                          // 期望的变量值。
        "AVG 数组平均值");                // 测试标题。
}
