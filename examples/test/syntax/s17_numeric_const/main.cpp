// 例程：数值 CONST（手册 syntax-17）。
// 验证内容：INT/REAL CONST 的值可由常量表达式计算，并可用作数组维度。
// 预期结果：samples 有 5 个元素，首项为 0.5，常量 N、Scale 可读。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"first", 0.5},   // 期望 first = 0.5。
            {"size", 5},   // 期望 size = 5。
            {"N", 5},   // 期望 N = 5。
            {"Scale", 0.5},   // 期望 Scale = 0.5。
        },                          // 期望的变量值。
        "数值 CONST");                // 测试标题。
}
