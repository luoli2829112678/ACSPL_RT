// 例程：DISP 不支持的格式符（负向回归）。
// 验证内容：未知格式说明符在编译期被拒绝。
// 预期结果：compile 阶段在第 2 行报告 [unsupported DISP format specifier]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        2,                     // 期望源码行号；0 表示不核对行号。
        "unsupported DISP format specifier",              // 期望的故障原因片段。
        "DISP 不支持的格式符",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::compile});  // 限定编译期或运行期。
}
