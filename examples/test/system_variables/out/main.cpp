// 例程：OUT 数字输出（手册 系统变量表）。
// 验证内容：按位和整字读写数字输出，写入只打印，读取默认返回 0。
// 预期结果：写入请求被打印，读取仍为 0。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"level", 0},   // 期望 level = 0。
        },                          // 期望的变量值。
        "OUT 数字输出",
        {"HRAPL OUT(0).2 = 1", "HRAPL OUT(1) = 255", "HRAPL OUT(0) -> 0"});   // 期望的 stdout 片段。
}
