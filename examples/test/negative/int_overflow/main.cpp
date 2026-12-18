// 例程：INT 赋值溢出（负向回归）。
// 验证内容：超出有符号 32 位范围的赋值触发运行故障。
// 预期结果：runtime 阶段在第 3 行报告 [INT overflow]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        3,                     // 期望源码行号；0 表示不核对行号。
        "INT overflow",              // 期望的故障原因片段。
        "INT 赋值溢出",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::runtime});  // 限定编译期或运行期。
}
