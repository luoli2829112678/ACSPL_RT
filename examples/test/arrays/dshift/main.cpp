// 例程：DSHIFT 数组左移（手册 数组函数表）。
// 验证内容：返回原首元素，余项左移一格，再把 value 写入指定索引。
// 预期结果：返回原首元素 1，数组变为 [2,3,9]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"first", 1},   // 期望 first = 1。
            {"a0", 2},   // 期望 a0 = 2。
            {"a1", 3},   // 期望 a1 = 3。
            {"a2", 9},   // 期望 a2 = 9。
        },                          // 期望的变量值。
        "DSHIFT 数组左移");                // 测试标题。
}
