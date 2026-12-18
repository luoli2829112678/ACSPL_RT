// 例程：SIZEOF 数组尺寸（手册 数组函数表）。
// 验证内容：省略 dim 返回元素总数，dim=1 返回列数，dim=2 返回行数。
// 预期结果：二维数组为 6,3,2；一维数组为 5,5,1。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"total", 6},   // 期望 total = 6。
            {"columns", 3},   // 期望 columns = 3。
            {"rows", 2},   // 期望 rows = 2。
            {"vtotal", 5},   // 期望 vtotal = 5。
            {"vcolumns", 5},   // 期望 vcolumns = 5。
            {"vrows", 1},   // 期望 vrows = 1。
        },                          // 期望的变量值。
        "SIZEOF 数组尺寸");                // 测试标题。
}
