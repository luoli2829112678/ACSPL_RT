// 例程：奇异矩阵求逆（负向回归）。
// 验证内容：奇异矩阵求逆在运行时触发故障。
// 预期结果：runtime 阶段在第 4 行报告 [singular or non-finite MATRIX operation]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        4,                     // 期望源码行号；0 表示不核对行号。
        "singular or non-finite MATRIX operation",              // 期望的故障原因片段。
        "奇异矩阵求逆",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::runtime});  // 限定编译期或运行期。
}
