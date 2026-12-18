// 例程：D-Buffer 的 STOP 必须是最后一条（负向回归）。
// 验证内容：D-Buffer 末尾 STOP 之后只允许空行和注释。
// 预期结果：编译期在第 4 行报告 [STOP must be the last statement in D-Buffer]。
#include "test_support.hpp"

int main()
{
    // 在临时目录写入 D-Buffer 和普通 Buffer，再核对编译故障。
    return acspl_test::check_fault_with_dbuffer(
        ACSPL_TEST_SCRIPT,          // 同目录普通 Buffer 脚本。
        R"dbuf(! stop not last
GLOBAL INT x
STOP
x = 1
)dbuf",       // 测试使用的 D-Buffer 内容。
        4,                     // 期望的源码行号。
        "STOP must be the last statement in D-Buffer",              // 期望的故障原因片段。
        "D-Buffer 的 STOP 必须是最后一条");               // 测试标题。
}
