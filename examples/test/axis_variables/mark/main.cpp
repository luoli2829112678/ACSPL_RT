// 例程：MARK 轴变量（手册 轴变量表）。
// 验证内容：最近捕获的第一路 MARK 位置。 当前默认轴变量占位实现返回 0，并打印查询参数。
// 预期结果：MARK 默认读取 0。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"value", 0},   // 期望 value = 0。
        },                          // 期望的变量值。
        "MARK 轴变量",
        {"ACSPL MARK 目标轴=[0] 读取值=0"});   // 期望的 stdout 片段。
}
