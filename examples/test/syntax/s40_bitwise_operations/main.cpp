// 例程：按位与、或、异或及移位（手册 syntax-40）。
// 验证内容：按位与、或、异或（二元 ~）、左右移及右移符号扩展。
// 预期结果：脚本无故障执行到 STOP；mask = 36，andValue = 2，orValue = 5，xorValue = 6，shifted = -4
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"mask", 36},   // 期望 mask = 36。
            {"andValue", 2},   // 期望 andValue = 2。
            {"orValue", 5},   // 期望 orValue = 5。
            {"xorValue", 6},   // 期望 xorValue = 6。
            {"shifted", -4},   // 期望 shifted = -4。
        },                          // 期望的变量值。
        "按位与、或、异或及移位");                // 测试标题。
}
