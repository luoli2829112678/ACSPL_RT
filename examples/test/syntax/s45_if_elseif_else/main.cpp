// 例程：IF、ELSEIF、ELSE、END（手册 syntax-45）。
// 验证内容：多行 IF / ELSEIF / ELSE 分支按条件选择执行。
// 预期结果：脚本无故障执行到 STOP；result = 5
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"result", 5},   // 期望 result = 5。
        },                          // 期望的变量值。
        "IF、ELSEIF、ELSE、END");                // 测试标题。
}
