// 例程：SPTP 轴控指令（手册 轴控指令目录）。
// 验证内容：脚本 SPTP 指令编译通过，并在执行周期把参数交给默认宿主桥接。
// 预期结果：默认轴控桥接打印包含关键参数的请求日志。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {},                         // 没有需要从宿主读取的变量。
        "SPTP 轴控指令",
        {"ACSPL SPTP/v 目标轴=[0,1] 目标位置=[100,200] 指定速度=是 速度=20", "ACSPL SPTP 目标轴=[0] 目标位置=[100] 指定速度=否"});   // 期望的 stdout 片段。
}
