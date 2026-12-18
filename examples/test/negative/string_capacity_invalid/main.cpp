// 例程：字符串容量必须在 1～254（负向回归）。
// 验证内容：超过 254 字节的字符串容量被编译拒绝。
// 预期结果：compile 阶段在第 2 行报告 [length 1..254]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        2,                     // 期望源码行号；0 表示不核对行号。
        "length 1..254",              // 期望的故障原因片段。
        "字符串容量必须在 1～254",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::compile});  // 限定编译期或运行期。
}
