// 例程：本地 CLI 单步与断点（手册 syntax-76）。
// 验证：debug 会话中的 break、continue、where、step、print、set、list、delete、quit。
#include "test_support.hpp"

int main()
{
    // 交互命令：在第 4 行设断点，命中后单步，再由宿主写入和读取变量。
    const std::string input =
        "break 4\n"
        "continue\n"
        "where\n"
        "step\n"
        "where\n"
        "print value\n"
        "set value 10\n"
        "print value\n"
        "list\n"
        "delete 4\n"
        "continue\n"
        "quit\n";
    return acspl_test::check_cli(
        "CLI debug session",
        {"debug", ACSPL_TEST_SCRIPT, "--max-ticks", "20"},   // 进入交互调试模式。
        0,                                                    // 正常退出且无故障。
        {"breakpoint at line 4",                              // continue 命中断点。
         "next 4:1",                                         // where 显示即将执行的第 4 行。
         "VALUE=3",                                           // 第 4 行执行后变量为 3。
         "VALUE=10",                                          // set 之后的宿主读取。
         "DONE at line 5"},                                   // 删除断点并继续到 STOP。
        input);                                               // 提供给 std::cin 的交互命令。
}
