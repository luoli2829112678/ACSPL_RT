// 例程：SET 轴控指令（手册 轴控指令目录）。
// 验证内容：脚本 SET 指令编译通过，并在执行周期把参数交给默认宿主桥接。
// 预期结果：默认轴控桥接打印包含关键参数的请求日志。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {},                         // 没有需要从宿主读取的变量。
        "SET 轴控指令",
        {"ACSPL SET 目标轴=[0] 位置变量=FPOS 位置=12.5", "ACSPL SET 目标轴=[1] 位置变量=RPOS 位置=-3", "ACSPL SET 目标轴=[2] 位置变量=APOS 位置=7.25"});   // 期望的 stdout 片段。
}
