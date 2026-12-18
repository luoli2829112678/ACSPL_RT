// 例程：数组维度 DIM1 与 DIM2（手册 syntax-25）。
// 验证内容：二维数组的 DIM1/DIM2、一维向量的 DIM2=0、标量的 DIM1=1 与 DIM2=0。
// 预期结果：脚本无故障执行到 STOP；rows = 2，columns = 3，vectorDim1 = 4，vectorDim2 = 0，scalarDim1 = 1，scalarDim2 = 0
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"rows", 2},   // 期望 rows = 2。
            {"columns", 3},   // 期望 columns = 3。
            {"vectorDim1", 4},   // 期望 vectorDim1 = 4。
            {"vectorDim2", 0},   // 期望 vectorDim2 = 0。
            {"scalarDim1", 1},   // 期望 scalarDim1 = 1。
            {"scalarDim2", 0},   // 期望 scalarDim2 = 0。
        },                          // 期望的变量值。
        "数组维度 DIM1 与 DIM2");                // 测试标题。
}
