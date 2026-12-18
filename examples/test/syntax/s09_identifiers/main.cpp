// 例程：标识符与保留字（手册 syntax-9）。
// 验证内容：变量名以下划线开头也是合法标识符。
// 预期结果：脚本无故障执行到 STOP；counter1 = 5，_local = 5
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"counter1", 5},   // 期望 counter1 = 5。
            {"_local", 5},   // 期望 _local = 5。
        },                          // 期望的变量值。
        "标识符与保留字");                // 测试标题。
}
