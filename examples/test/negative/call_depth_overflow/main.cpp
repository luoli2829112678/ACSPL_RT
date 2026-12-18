// 例程：CALL 调用栈深度溢出（负向回归）。
// 验证内容：超过 32 层 CALL 嵌套在运行时报告调用栈溢出。
// 预期结果：runtime 阶段在第 0 行报告 [CALL stack overflow]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        0,                     // 期望源码行号；0 表示不核对行号。
        "CALL stack overflow",              // 期望的故障原因片段。
        "CALL 调用栈深度溢出",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::runtime});  // 限定编译期或运行期。
}
