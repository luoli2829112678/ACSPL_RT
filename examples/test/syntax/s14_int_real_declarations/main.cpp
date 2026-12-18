// 例程：INT 与 REAL 声明（手册 syntax-14）。
// 验证内容：同一声明列出多个同类型变量，未指定初值时从零开始。
// 预期结果：脚本无故障执行到 STOP；count = 0，mode = 0，position = 1.25
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"count", 0},   // 期望 count = 0。
            {"mode", 0},   // 期望 mode = 0。
            {"position", 1.25},   // 期望 position = 1.25。
        },                          // 期望的变量值。
        "INT 与 REAL 声明");                // 测试标题。
}
