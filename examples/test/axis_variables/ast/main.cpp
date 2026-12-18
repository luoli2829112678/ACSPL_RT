// 例程：AST 轴变量（手册 轴变量表）。
// 验证内容：轴运动和任务状态位。 当前默认轴变量占位实现返回 0，并打印查询参数。
// 预期结果：AST 默认读取 0。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"move", 0},   // 期望 move = 0。
            {"hold", 0},   // 期望 hold = 0。
            {"accFlag", 0},   // 期望 accFlag = 0。
        },                          // 期望的变量值。
        "AST 轴变量",
        {"ACSPL AST 目标轴=[0] 读取值=0"});   // 期望的 stdout 片段。
}
