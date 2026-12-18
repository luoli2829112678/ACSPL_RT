// 例程：STRUCT 实例与点号访问（手册 syntax-28）。
// 验证内容：通过点号读写结构体字段和数组元素。
// 预期结果：脚本无故障执行到 STOP；readback = 7
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"readback", 7},   // 期望 readback = 7。
        },                          // 期望的变量值。
        "STRUCT 实例与点号访问");                // 测试标题。
}
