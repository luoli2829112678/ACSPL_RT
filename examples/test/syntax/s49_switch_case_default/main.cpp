// 例程：SWITCH、CASE、DEFAULT（手册 syntax-49）。
// 验证内容：SWITCH 按 INT 选择表达式进入互不重复的常量分支，DEFAULT 兜底。
// 预期结果：脚本无故障执行到 STOP；result = 5，other = 9
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"result", 5},   // 期望 result = 5。
            {"other", 9},   // 期望 other = 9。
        },                          // 期望的变量值。
        "SWITCH、CASE、DEFAULT");                // 测试标题。
}
