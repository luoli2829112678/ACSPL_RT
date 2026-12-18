// 例程：普通函数不支持递归（负向回归）。
// 验证内容：同一函数重入在运行时报告递归调用。
// 预期结果：runtime 阶段在第 7 行报告 [recursive function call]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        7,                     // 期望源码行号；0 表示不核对行号。
        "recursive function call",              // 期望的故障原因片段。
        "普通函数不支持递归",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::runtime});  // 限定编译期或运行期。
}
