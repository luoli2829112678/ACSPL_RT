// 例程：CEIL 数值函数（手册 数值函数表）。
// 验证内容：向正无穷取整，结果为 REAL。 测试调用 CEIL(-1.2)。
// 预期结果：value = -1。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"value", -1, 1e-12},   // 期望 value = -1。
        },                          // 期望的变量值。
        "CEIL 数值函数");                // 测试标题。
}
