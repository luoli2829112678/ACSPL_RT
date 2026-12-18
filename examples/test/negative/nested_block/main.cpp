// 例程：BLOCK 内不能嵌套 BLOCK（负向回归）。
// 验证内容：BLOCK 内再次出现 BLOCK 被拒绝。
// 预期结果：compile 阶段在第 4 行报告 [unsupported declaration or control structure in BLOCK]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        4,                     // 期望源码行号；0 表示不核对行号。
        "unsupported declaration or control structure in BLOCK",              // 期望的故障原因片段。
        "BLOCK 内不能嵌套 BLOCK",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::compile});  // 限定编译期或运行期。
}
