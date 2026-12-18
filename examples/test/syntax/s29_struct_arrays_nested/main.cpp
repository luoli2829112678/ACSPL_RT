// 例程：STRUCT 数组与嵌套数组（手册 syntax-29）。
// 验证内容：结构体实例一维数组和嵌套结构体数组字段的独立存储与下标访问。
// 预期结果：脚本无故障执行到 STOP；readback = 5
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"readback", 5},   // 期望 readback = 5。
        },                          // 期望的变量值。
        "STRUCT 数组与嵌套数组");                // 测试标题。
}
