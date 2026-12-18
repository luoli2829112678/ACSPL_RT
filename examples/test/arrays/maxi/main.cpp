// 例程：MAXI 最大值索引（手册 数组函数表）。
// 验证内容：并列时取按行优先遇到的第一项；二维返回原列索引。
// 预期结果：脚本无故障执行到 STOP；twoD = 1，oneD = 2
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"twoD", 1},   // 期望 twoD = 1。
            {"oneD", 2},   // 期望 oneD = 2。
        },                          // 期望的变量值。
        "MAXI 最大值索引");                // 测试标题。
}
