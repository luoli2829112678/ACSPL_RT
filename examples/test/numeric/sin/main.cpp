// 例程：SIN 数值函数（手册 数值函数表）。
// 验证内容：返回正弦，角度参数为弧度。 测试调用 SIN(0)。
// 预期结果：value = 0。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"value", 0, 1e-12},   // 期望 value = 0。
        },                          // 期望的变量值。
        "SIN 数值函数");                // 测试标题。
}
