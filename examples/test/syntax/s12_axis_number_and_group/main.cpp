// 例程：轴号与轴组参数（手册 syntax-12）。
// 验证内容：INT 变量可以作为轴号，括号轴组按顺序传入宿主桥接。
// 预期结果：ENABLE 收到轴组 [0,1]，X、Y 保持初值。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"X", 0},   // 期望 X = 0。
            {"Y", 1},   // 期望 Y = 1。
        },                          // 期望的变量值。
        "轴号与轴组参数",
        {"ACSPL ENABLE 目标轴=[0,1]"});   // 期望的 stdout 片段。
}
