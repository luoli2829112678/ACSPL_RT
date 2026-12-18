// 例程：TILL 条件不能调用跨周期函数（负向回归）。
// 验证内容：TILL 条件中出现脚本函数调用被拒绝。
// 预期结果：compile 阶段在第 4 行报告 [TILL condition cannot suspend inside a function call]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        4,                     // 期望源码行号；0 表示不核对行号。
        "TILL condition cannot suspend inside a function call",              // 期望的故障原因片段。
        "TILL 条件不能调用跨周期函数",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::compile});  // 限定编译期或运行期。
}
