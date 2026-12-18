// 例程：REAL 到 INT 赋值（手册 syntax-15）。
// 验证内容：脚本赋值取最近整数，正负半整数都向远离零的方向舍入。
// 预期结果：脚本无故障执行到 STOP；positive = 3，negative = -3
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"positive", 3},   // 期望 positive = 3。
            {"negative", -3},   // 期望 negative = -3。
        },                          // 期望的变量值。
        "REAL 到 INT 赋值");                // 测试标题。
}
