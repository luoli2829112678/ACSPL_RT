// 例程：SLAVE 轴控指令（手册 轴控指令目录）。
// 验证内容：脚本 SLAVE 指令编译通过，并在执行周期把参数交给默认宿主桥接。
// 预期结果：默认轴控桥接打印包含关键参数的请求日志。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {},                         // 没有需要从宿主读取的变量。
        "SLAVE 轴控指令",
        {"ACSPL SLAVE/p/t 目标轴=[0]", "锁定方式=位置锁定", "下限=-500", "上限=500"});   // 期望的 stdout 片段。
}
