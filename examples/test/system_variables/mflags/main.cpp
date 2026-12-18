// 例程：MFLAGS 电机配置位（手册 系统变量表）。
// 验证内容：按整字、位号和命名位读写 MFLAGS，默认读 0，写入只打印。
// 预期结果：读取值均为 0，写入日志打印对应位号和值。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"word", 0},   // 期望 word = 0。
            {"bit", 0},   // 期望 bit = 0。
            {"named", 0},   // 期望 named = 0。
        },                          // 期望的变量值。
        "MFLAGS 电机配置位",
        {"HRAPL MFLAGS(0).17 = 1", "HRAPL MFLAGS(1) = 7", "HRAPL MFLAGS(0) -> 0"});   // 期望的 stdout 片段。
}
