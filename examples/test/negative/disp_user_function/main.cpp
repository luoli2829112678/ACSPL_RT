// 例程：DISP 不能调用脚本函数（负向回归）。
// 验证内容：DISP 参数中的脚本函数调用被拒绝。
// 预期结果：compile 阶段在第 3 行报告 [DISP cannot call a user-defined function]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        3,                     // 期望源码行号；0 表示不核对行号。
        "DISP cannot call a user-defined function",              // 期望的故障原因片段。
        "DISP 不能调用脚本函数",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::compile});  // 限定编译期或运行期。
}
