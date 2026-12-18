// 例程：D-Buffer 私有实例不可直接访问（负向回归）。
// 验证内容：D-Buffer 中不带 GLOBAL 的 Counter scratch 实例对普通 Buffer 不可见。
// 预期结果：编译期在第 3 行报告 [unknown variable: SCRATCH.VALUE]。
#include "test_support.hpp"

int main()
{
    // 在临时目录写入 D-Buffer 和普通 Buffer，再核对编译故障。
    return acspl_test::check_fault_with_dbuffer(
        ACSPL_TEST_SCRIPT,          // 同目录普通 Buffer 脚本。
        R"dbuf(! D-Buffer private
STRUCT Counter {
    INT value
}
Counter scratch
GLOBAL INT x
STOP
)dbuf",       // 测试使用的 D-Buffer 内容。
        3,                     // 期望的源码行号。
        "unknown variable: SCRATCH.VALUE",              // 期望的故障原因片段。
        "D-Buffer 私有实例不可直接访问");               // 测试标题。
}
