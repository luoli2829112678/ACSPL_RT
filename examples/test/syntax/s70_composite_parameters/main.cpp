// 例程：数组与复合形参（手册 syntax-70）。
// 验证内容：普通函数接收同类型结构体实例，直接读写其中的标量和固定数组字段。
// 预期结果：b.value 改为 5，b.data(0) 改为 1.5。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"value", 5},   // 期望 value = 5。
            {"first", 1.5},   // 期望 first = 1.5。
        },                          // 期望的变量值。
        "数组与复合形参");                // 测试标题。
}
