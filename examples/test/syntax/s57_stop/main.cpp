// 例程：STOP 本 Buffer（手册 syntax-57）。
// 验证内容：无参数 STOP 结束本 Buffer，并保留已编译代码和变量供查询。
// 预期结果：STOP 后读取 n 得到 1。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"n", 1},   // 期望 n = 1。
        },                          // 期望的变量值。
        "STOP 本 Buffer");                // 测试标题。
}
