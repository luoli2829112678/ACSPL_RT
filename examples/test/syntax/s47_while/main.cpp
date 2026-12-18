// 例程：WHILE 与 END（手册 syntax-47）。
// 验证内容：WHILE 每轮重新求值，回跳可跨周期。
// 预期结果：脚本无故障执行到 STOP；n = 3
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"n", 3},   // 期望 n = 3。
        },                          // 期望的变量值。
        "WHILE 与 END");                // 测试标题。
}
