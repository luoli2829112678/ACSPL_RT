// 例程：LOOP 与 END（手册 syntax-48）。
// 验证内容：LOOP 入口计算次数并按最近整数转换（2.6 转为 3）。
// 预期结果：脚本无故障执行到 STOP；n = 3，m = 3
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"n", 3},   // 期望 n = 3。
            {"m", 3},   // 期望 m = 3。
        },                          // 期望的变量值。
        "LOOP 与 END");                // 测试标题。
}
