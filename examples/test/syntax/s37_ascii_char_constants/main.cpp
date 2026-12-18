// 例程：ASCII 字符常量（手册 syntax-37）。
// 验证内容：字符常量的 ASCII 码值，保留大小写和引号内的标点。
// 预期结果：脚本无故障执行到 STOP；code = 65，lower = 97，bang = 33
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"code", 65},   // 期望 code = 65。
            {"lower", 97},   // 期望 lower = 97。
            {"bang", 33},   // 期望 bang = 33。
        },                          // 期望的变量值。
        "ASCII 字符常量");                // 测试标题。
}
