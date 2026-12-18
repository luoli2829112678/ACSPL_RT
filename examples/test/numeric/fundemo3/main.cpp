// 例程：FUNDEMO3 宿主函数（手册 自有函数示例）。
// 验证内容：双参数和嵌套调用。
// 预期结果：value = 8。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"value", 8},   // 期望 value = 8。
        },                          // 期望的变量值。
        "FUNDEMO3 宿主函数");                // 测试标题。
}
