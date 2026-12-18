// 例程：普通函数漏执行 RET（负向回归）。
// 验证内容：函数执行到右花括号仍未 RET，运行时报告 1208。
// 预期结果：runtime 阶段在第 10 行报告 [function ended without RET (1208)]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        10,                     // 期望源码行号；0 表示不核对行号。
        "function ended without RET (1208)",              // 期望的故障原因片段。
        "普通函数漏执行 RET",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::runtime});  // 限定编译期或运行期。
}
