// 例程：ENABLE 表达式桥接（手册 自定义数值桥接）。
// 验证内容：ENABLE(0) 作为表达式调用 HRAPL_InvokeEnable，未绑定回调时打印使能请求并返回 0。
// 预期结果：flag 得到 0，并打印 0 号轴使能请求。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"flag", 0},   // 期望 flag = 0。
        },                          // 期望的变量值。
        "ENABLE 表达式桥接",
        {"ACSPL ENABLE 目标轴=[0]"});   // 期望的 stdout 片段。
}
