// 例程：行尾注释与空行（手册 syntax-8）。
// 验证内容：感叹号在引号外开始注释，空行和注释不占执行周期，字符串中的感叹号原样输出。
// 预期结果：count = 2，且 DISP 输出 Ready!。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"count", 2},   // 期望 count = 2。
        },                          // 期望的变量值。
        "行尾注释与空行",
        {"Ready!"});   // 期望的 stdout 片段。
}
