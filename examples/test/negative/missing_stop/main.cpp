// 例程：执行到末尾未执行 STOP（负向回归）。
// 验证内容：没有 STOP 时运行时报告 3114。
// 预期结果：runtime 阶段在第 3 行报告 [program finished without a STOP command (3114)]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        3,                     // 期望源码行号；0 表示不核对行号。
        "program finished without a STOP command (3114)",              // 期望的故障原因片段。
        "执行到末尾未执行 STOP",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::runtime});  // 限定编译期或运行期。
}
