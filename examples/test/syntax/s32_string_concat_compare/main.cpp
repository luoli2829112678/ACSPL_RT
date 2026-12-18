// 例程：STRING 拼接与比较（手册 syntax-32）。
// 验证内容：用 + 拼接字符串，按字节区分大小写地用 =、<> 比较。
// 预期结果：脚本无故障执行到 STOP；ready = 1，different = 0
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"ready", 1},   // 期望 ready = 1。
            {"different", 0},   // 期望 different = 0。
        },                          // 期望的变量值。
        "STRING 拼接与比较");                // 测试标题。
}
