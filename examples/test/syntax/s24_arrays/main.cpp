// 例程：一维、二维数组声明和下标（手册 syntax-24）。
// 验证内容：声明一维和二维数组，并按行列下标读写。
// 预期结果：sample(0) 为 5。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"result", 5},   // 期望 result = 5。
        },                          // 期望的变量值。
        "一维、二维数组声明和下标");                // 测试标题。
}
