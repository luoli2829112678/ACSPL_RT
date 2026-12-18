// 例程：INT 后置自增（手册 syntax-42）。
// 验证内容：后置自增用于 INT 标量、数组元素和结构体字段，表达式取旧值。
// 预期结果：脚本无故障执行到 STOP；before = 2，counter = 4，beforeArr = 5，afterArr = 6，beforeField = 9，afterField = 10
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"before", 2},   // 期望 before = 2。
            {"counter", 4},   // 期望 counter = 4。
            {"beforeArr", 5},   // 期望 beforeArr = 5。
            {"afterArr", 6},   // 期望 afterArr = 6。
            {"beforeField", 9},   // 期望 beforeField = 9。
            {"afterField", 10},   // 期望 afterField = 10。
        },                          // 期望的变量值。
        "INT 后置自增");                // 测试标题。
}
