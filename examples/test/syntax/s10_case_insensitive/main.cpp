// 例程：关键字与名称大小写（手册 syntax-10）。
// 验证内容：关键字不区分大小写，变量名也不区分大小写。
// 预期结果：Counter、counter 和 COUNTER 是同一变量，最终为 3。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"counter", 3},   // 期望 counter = 3。
        },                          // 期望的变量值。
        "关键字与名称大小写");                // 测试标题。
}
