// 例程：BPTP 轴控指令（手册 轴控指令目录）。
// 验证内容：脚本 BPTP 指令编译通过，并在执行周期把参数交给默认宿主桥接。
// 预期结果：默认轴控桥接打印包含关键参数的请求日志。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {},                         // 没有需要从宿主读取的变量。
        "BPTP 轴控指令",
        {"ACSPL BPTP/2 目标轴=[0,1]", "目标位置=[1,2]", "启用20千赫模式=是", "ACSPL BPTP/d/v 目标轴=[0]", "指定运动时间(秒)=0.5", "指定速度=是 速度=5"});   // 期望的 stdout 片段。
}
