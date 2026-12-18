// 例程：AXISDEF 轴名别名（手册 syntax-13）。
// 验证内容：本地 AXISDEF 定义轴别名，别名可参与整数表达式。
// 预期结果：脚本无故障执行到 STOP；axis_number = 1
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"axis_number", 1},   // 期望 axis_number = 1。
        },                          // 期望的变量值。
        "AXISDEF 轴名别名");                // 测试标题。
}
