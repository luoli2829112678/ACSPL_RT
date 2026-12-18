// 例程：函数内不能跳转到 Buffer 标签（负向回归）。
// 验证内容：函数体内的 GOTO 被编译拒绝。
// 预期结果：compile 阶段在第 5 行报告 [a function cannot jump to a Buffer label]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        5,                     // 期望源码行号；0 表示不核对行号。
        "a function cannot jump to a Buffer label",              // 期望的故障原因片段。
        "函数内不能跳转到 Buffer 标签",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::compile});  // 限定编译期或运行期。
}
