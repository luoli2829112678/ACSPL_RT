// 例程：CALL 与子程序 RET（手册 syntax-52）。
// 验证内容：CALL 进入同 Buffer 子程序，支持嵌套调用并返回同一行的下一条命令。
// 预期结果：AddOne 加 1，AddTwo 加 2，返回主程序后再加 2，n 为 5。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"n", 5},   // 期望 n = 5。
        },                          // 期望的变量值。
        "CALL 与子程序 RET");                // 测试标题。
}
