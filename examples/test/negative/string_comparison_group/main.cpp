// 例程：字符串比较缺少括号（负向回归）。
// 验证内容：字符串比较必须写成 (a+b = c) 形式，编译拒绝歧义写法。
// 预期结果：compile 阶段在第 4 行报告 [STRING comparisons require = or <>]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        4,                     // 期望源码行号；0 表示不核对行号。
        "STRING comparisons require = or <>",              // 期望的故障原因片段。
        "字符串比较缺少括号",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::compile});  // 限定编译期或运行期。
}
