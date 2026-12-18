// 例程：SETCONF 阈值设置未实现（负向回归）。
// 验证内容：原厂 SETCONF 未实现，编译报告未知函数。
// 预期结果：compile 阶段在第 2 行报告 [unknown function: SETCONF]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        2,                     // 期望源码行号；0 表示不核对行号。
        "unknown function: SETCONF",              // 期望的故障原因片段。
        "SETCONF 阈值设置未实现",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::compile});  // 限定编译期或运行期。
}
