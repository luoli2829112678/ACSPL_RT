// 例程：程序行与分号（手册 syntax-7）。
// 验证内容：同一执行单元内按顺序执行分号分隔的赋值语句。
// 预期结果：a = 1，b = 3。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"a", 1},   // 期望 a = 1。
            {"b", 3},   // 期望 b = 3。
        },                          // 期望的变量值。
        "程序行与分号");                // 测试标题。
}
