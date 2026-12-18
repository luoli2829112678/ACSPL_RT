// 例程：行内 IF（手册 syntax-46）。
// 验证内容：行内 IF 用分号分隔语句并以 END 收尾。
// 预期结果：脚本无故障执行到 STOP；n = 3
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"n", 3},   // 期望 n = 3。
        },                          // 期望的变量值。
        "行内 IF");                // 测试标题。
}
