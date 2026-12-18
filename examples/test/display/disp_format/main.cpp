// 例程：DISP 格式化输出（手册 文本输出表）。
// 验证内容：向标准输出写入格式化数值和字符串并输出换行。
// 预期结果：输出 位置 12.50，状态 OK 并换行。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {},                         // 没有需要从宿主读取的变量。
        "DISP 格式化输出",
        {"位置 12.50，状态 OK"});   // 期望的 stdout 片段。
}
