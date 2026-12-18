// 例程：不支持的 ALL 轴写法（负向回归）。
// 验证内容：PTP 不接受 ALL 轴列表。
// 预期结果：compile 阶段在第 2 行报告 [PTP does not support ALL]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        2,                     // 期望源码行号；0 表示不核对行号。
        "PTP does not support ALL",              // 期望的故障原因片段。
        "不支持的 ALL 轴写法",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::compile});  // 限定编译期或运行期。
}
