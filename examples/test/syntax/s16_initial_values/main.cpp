// 例程：编译期初值（手册 syntax-16）。
// 验证内容：标量、二维数组和字符串支持编译期初值，数组按嵌套括号初始化。
// 预期结果：mode = 2，values(1)(0) = 3，title 为 Ready。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"mode", 2},   // 期望 mode = 2。
            {"corner", 3},   // 期望 corner = 3。
            {"titleOk", 1},   // 期望 titleOk = 1。
        },                          // 期望的变量值。
        "编译期初值");                // 测试标题。
}
