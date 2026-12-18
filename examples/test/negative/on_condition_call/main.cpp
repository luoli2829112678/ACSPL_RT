// 例程：ON 条件不能调用跨周期函数（负向回归）。
// 验证内容：ON 条件中的脚本函数调用被编译拒绝。
// 预期结果：compile 阶段在第 4 行报告 [ON condition cannot suspend]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        4,                     // 期望源码行号；0 表示不核对行号。
        "ON condition cannot suspend",              // 期望的故障原因片段。
        "ON 条件不能调用跨周期函数",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::compile});  // 限定编译期或运行期。
}
