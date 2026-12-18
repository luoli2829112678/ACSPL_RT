// 例程：一元负号、位取反、逻辑非（手册 syntax-41）。
// 验证内容：一元负号、位取反 ~、逻辑非 ^ 和一元正号。
// 预期结果：脚本无故障执行到 STOP；mask = -17，flag = 1，plus = 7，notFive = 0
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"mask", -17},   // 期望 mask = -17。
            {"flag", 1},   // 期望 flag = 1。
            {"plus", 7},   // 期望 plus = 7。
            {"notFive", 0},   // 期望 notFive = 0。
        },                          // 期望的变量值。
        "一元负号、位取反、逻辑非");                // 测试标题。
}
