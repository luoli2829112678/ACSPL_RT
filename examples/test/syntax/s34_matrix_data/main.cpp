// 例程：MATRIX 二维数据（手册 syntax-34）。
// 验证内容：MATRIX 声明、二维初始化形状和普通二维下标访问。
// 预期结果：m(1)(0) 被改写为 10。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"readback", 10},   // 期望 readback = 10。
        },                          // 期望的变量值。
        "MATRIX 二维数据");                // 测试标题。
}
