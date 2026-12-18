// 例程：普通函数局部只支持标量（负向回归）。
// 验证内容：普通函数局部数组声明被编译拒绝。
// 预期结果：compile 阶段在第 7 行报告 [expected scalar function local]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        7,                     // 期望源码行号；0 表示不核对行号。
        "expected scalar function local",              // 期望的故障原因片段。
        "普通函数局部只支持标量",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::compile});  // 限定编译期或运行期。
}
