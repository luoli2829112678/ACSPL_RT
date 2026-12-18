// 例程：DISP 标量与格式化（手册 syntax-58）。
// 验证内容：DISP 同时输出数值格式和 STRING 变量。
// 预期结果：打印 value=1.25, state=Ready。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {},                         // 没有需要从宿主读取的变量。
        "DISP 标量与格式化",
        {"value=1.25, state=Ready"});   // 期望的 stdout 片段。
}
