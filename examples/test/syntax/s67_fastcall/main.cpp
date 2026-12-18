// 例程：FASTCALL 声明、定义与调用（手册 syntax-67）。
// 验证内容：FASTCALL 函数在同一执行单元内完成并返回结果。
// 预期结果：脚本无故障执行到 STOP；result = 6
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"result", 6},   // 期望 result = 6。
        },                          // 期望的变量值。
        "FASTCALL 声明、定义与调用");                // 测试标题。
}
