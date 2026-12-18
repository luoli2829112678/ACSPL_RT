// 例程：FASTCALL 不能调用用户函数（负向回归）。
// 验证内容：FASTCALL 调用脚本函数被拒绝。
// 预期结果：compile 阶段在第 8 行报告 [FASTCALL cannot call a user-defined function]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        8,                     // 期望源码行号；0 表示不核对行号。
        "FASTCALL cannot call a user-defined function",              // 期望的故障原因片段。
        "FASTCALL 不能调用用户函数",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::compile});  // 限定编译期或运行期。
}
