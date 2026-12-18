// 例程：普通变量赋值（手册 syntax-23）。
// 验证内容：向可写用户标量赋值。
// 预期结果：脚本无故障执行到 STOP；x = 6
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"x", 6},   // 期望 x = 6。
        },                          // 期望的变量值。
        "普通变量赋值");                // 测试标题。
}
