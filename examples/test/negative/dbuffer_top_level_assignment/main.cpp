// 例程：D-Buffer 顶层禁止赋值（负向回归）。
// 验证内容：D-Buffer 顶层只允许声明、函数定义和可选的末尾 STOP。
// 预期结果：编译期在第 3 行报告 [D-Buffer accepts declarations and an optional final STOP only]。
#include "test_support.hpp"

int main()
{
    // 在临时目录写入 D-Buffer 和普通 Buffer，再核对编译故障。
    return acspl_test::check_fault_with_dbuffer(
        ACSPL_TEST_SCRIPT,          // 同目录普通 Buffer 脚本。
        R"dbuf(! top-level assignment
GLOBAL INT x
x = 1
STOP
)dbuf",       // 测试使用的 D-Buffer 内容。
        3,                     // 期望的源码行号。
        "D-Buffer accepts declarations and an optional final STOP only",              // 期望的故障原因片段。
        "D-Buffer 顶层禁止赋值");               // 测试标题。
}
