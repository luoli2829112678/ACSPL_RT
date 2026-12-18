// 例程：REF 引用参数（手册 syntax-69）。
// 验证内容：普通函数和 FASTCALL 的同类型标量 REF 参数直接修改调用者变量。
// 预期结果：x 被引用修改为 2，y 被 FASTCALL 引用修改为 10。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"x", 2},   // 期望 x = 2。
            {"y", 10},   // 期望 y = 10。
            {"doubled", 10},   // 期望 doubled = 10。
        },                          // 期望的变量值。
        "REF 引用参数");                // 测试标题。
}
