// 例程：PST Buffer 状态字（手册 系统变量表）。
// 验证内容：脚本读取自身 PST 位：#COMPILED、#RUN、#SUSPEND、#DEBUG 和未知编号。
// 预期结果：运行中状态字为 3，COMPILED/RUN 为 1，SUSPEND/DEBUG 为 0，未知编号为 0。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"mask", 3},   // 期望 mask = 3。
            {"compiled", 1},   // 期望 compiled = 1。
            {"run", 1},   // 期望 run = 1。
            {"suspend", 0},   // 期望 suspend = 0。
            {"debug", 0},   // 期望 debug = 0。
            {"missing", 0},   // 期望 missing = 0。
        },                          // 期望的变量值。
        "PST Buffer 状态字");                // 测试标题。
}
