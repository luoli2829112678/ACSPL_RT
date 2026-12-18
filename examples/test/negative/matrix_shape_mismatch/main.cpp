// 例程：矩阵运算维度不匹配（负向回归）。
// 验证内容：编译期检查矩阵输入和输出尺寸。
// 预期结果：compile 阶段在第 5 行报告 [MATRIX operation dimensions do not match]。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，核对故障阶段、源码行号和原因。
    return acspl_test::check_fault(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        5,                     // 期望源码行号；0 表示不核对行号。
        "MATRIX operation dimensions do not match",              // 期望的故障原因片段。
        "矩阵运算维度不匹配",                // 测试标题。
        acspl_test::FaultOptions{acspl_test::FaultStage::compile});  // 限定编译期或运行期。
}
