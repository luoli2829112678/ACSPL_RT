// 例程：MAX 数组最大值（手册 数组函数表）。
// 验证内容：返回一维区间和二维矩形内的最大元素。
// 预期结果：脚本无故障执行到 STOP；oneD = 7，twoD = 9
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"oneD", 7},   // 期望 oneD = 7。
            {"twoD", 9},   // 期望 twoD = 9。
        },                          // 期望的变量值。
        "MAX 数组最大值");                // 测试标题。
}
