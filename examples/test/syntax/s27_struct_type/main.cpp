// 例程：STRUCT 类型和字段（手册 syntax-27）。
// 验证内容：定义 STRUCT 类型，字段可包含 INT、REAL 数组，并声明实例。
// 预期结果：类型定义与实例声明编译通过并执行到 STOP。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {},                         // 没有需要从宿主读取的变量。
        "STRUCT 类型和字段");                // 测试标题。
}
