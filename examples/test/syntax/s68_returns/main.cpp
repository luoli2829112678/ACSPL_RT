// 例程：INT、REAL、VOID 返回和 RET（手册 syntax-68）。
// 验证内容：FASTCALL 支持 REAL、INT 舍入和 VOID 空 RET；普通函数同样支持三种返回类型。
// 预期结果：Average 返回 2，RoundToInt(2.5) 舍入为 3，VOID 函数空 RET。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"result", 2},   // 期望 result = 2。
            {"rounded", 3},   // 期望 rounded = 3。
        },                          // 期望的变量值。
        "INT、REAL、VOID 返回和 RET");                // 测试标题。
}
