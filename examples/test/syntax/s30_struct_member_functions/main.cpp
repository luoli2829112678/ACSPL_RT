// 例程：STRUCT 成员函数与整结构传递（手册 syntax-30）。
// 验证内容：在 STRUCT 类型内定义成员方法并调用，方法可直接修改实例字段。
// 预期结果：脚本无故障执行到 STOP；readback = 1
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"readback", 1},   // 期望 readback = 1。
        },                          // 期望的变量值。
        "STRUCT 成员函数与整结构传递");                // 测试标题。
}
