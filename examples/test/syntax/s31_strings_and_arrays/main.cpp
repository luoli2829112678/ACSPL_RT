// 例程：STRING 与 STRING 数组（手册 syntax-31）。
// 验证内容：STRING 和 STRING 数组的声明、数组初值与元素赋值。
// 预期结果：message 为 Hi。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"same", 1},   // 期望 same = 1。
        },                          // 期望的变量值。
        "STRING 与 STRING 数组");                // 测试标题。
}
