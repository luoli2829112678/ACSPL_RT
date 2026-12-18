// 例程：十进制、十六进制与二进制常量（手册 syntax-36）。
// 验证内容：十六进制、二进制、指数常量按 32 位字解释符号位。
// 预期结果：脚本无故障执行到 STOP；mask = 19，minusOne = -1，level = 0.025
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"mask", 19},   // 期望 mask = 19。
            {"minusOne", -1},   // 期望 minusOne = -1。
            {"level", 0.025},   // 期望 level = 0.025。
        },                          // 期望的变量值。
        "十进制、十六进制与二进制常量");                // 测试标题。
}
