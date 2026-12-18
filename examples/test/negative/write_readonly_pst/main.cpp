// 例程：PST 只读不可写（负向回归）。
// 验证内容：PST 只读，写入被编译拒绝。
// 预期结果：compile 阶段在第 3 行报告 [read-only system variable: PST]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        3,                     // 期望源码行号；0 表示不核对行号。
        "read-only system variable: PST",              // 期望的故障原因片段。
        "PST 只读不可写",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::compile});  // 限定编译期或运行期。
}
