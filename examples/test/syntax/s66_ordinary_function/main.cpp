// 例程：普通跨周期脚本函数（手册 syntax-66）。
// 验证内容：普通函数前置声明、主程序 STOP 后定义，函数体内 WAIT 跨周期后返回。
// 预期结果：等待完成后 result 为 6。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"result", 6},   // 期望 result = 6。
        },                          // 期望的变量值。
        "普通跨周期脚本函数");                // 测试标题。
}
