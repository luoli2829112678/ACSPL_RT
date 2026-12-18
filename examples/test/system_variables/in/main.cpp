// 例程：IN 数字输入（手册 系统变量表）。
// 验证内容：只读数字输入字和位，默认返回 0。
// 预期结果：读取均为 0，并打印查询参数。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"level", 0},   // 期望 level = 0。
            {"word", 0},   // 期望 word = 0。
        },                          // 期望的变量值。
        "IN 数字输入",
        {"HRAPL IN(0) -> 0"});   // 期望的 stdout 片段。
}
