// 例程：标签与 GOTO（手册 syntax-51）。
// 验证内容：标签可前向引用并与命令写在同一行，GOTO 跳到标签并跳过中间赋值。
// 预期结果：脚本无故障执行到 STOP；n = 7
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"n", 7},   // 期望 n = 7。
        },                          // 期望的变量值。
        "标签与 GOTO");                // 测试标题。
}
