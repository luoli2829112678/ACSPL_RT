// 例程：系统状态命名位与系统 I/O（手册 syntax-44）。
// 验证内容：IN 只读、OUT 按位读写，默认占位实现打印写入并返回 0。
// 预期结果：脚本无故障执行到 STOP；inputBit = 0，outRead = 0
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"inputBit", 0},   // 期望 inputBit = 0。
            {"outRead", 0},   // 期望 outRead = 0。
        },                          // 期望的变量值。
        "系统状态命名位与系统 I/O",
        {"HRAPL IN(0) -> 0", "HRAPL OUT(0).2 = 0"});   // 期望的 stdout 片段。
}
