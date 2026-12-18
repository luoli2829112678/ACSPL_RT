// 例程：LOCAL 与默认 Buffer 作用域（手册 syntax-18）。
// 验证内容：支持 LOCAL REAL、INT LOCAL 和默认局部变量声明。
// 预期结果：脚本无故障执行到 STOP；count = 2，offset = 0，gain = 0
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"count", 2},   // 期望 count = 2。
            {"offset", 0},   // 期望 offset = 0。
            {"gain", 0},   // 期望 gain = 0。
        },                          // 期望的变量值。
        "LOCAL 与默认 Buffer 作用域");                // 测试标题。
}
