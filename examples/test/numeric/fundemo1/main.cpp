// 例程：FUNDEMO1 宿主函数（手册 自有函数示例）。
// 验证内容：零参数宿主调用。
// 预期结果：value = 10。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"value", 10},   // 期望 value = 10。
        },                          // 期望的变量值。
        "FUNDEMO1 宿主函数");                // 测试标题。
}
