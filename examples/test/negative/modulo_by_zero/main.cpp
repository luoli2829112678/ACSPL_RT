// 例程：取模零（负向回归）。
// 验证内容：对零取模触发运行故障。
// 预期结果：runtime 阶段在第 4 行报告 [modulo by zero]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        4,                     // 期望源码行号；0 表示不核对行号。
        "modulo by zero",              // 期望的故障原因片段。
        "取模零",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::runtime});  // 限定编译期或运行期。
}
