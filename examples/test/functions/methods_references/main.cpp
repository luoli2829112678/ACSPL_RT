// 例程：方法、引用和普通函数（手册 公共声明和跨周期调用）。
// 验证内容：结构体成员方法（类型内和类型名::实现）、整结构参数、标量 REF、跨周期嵌套函数调用。
// 预期结果：meter.value=5、count=2、total=5.5、compute 返回 11，最终 result=16.5。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"result", 16.5},   // 期望 result = 16.5。
            {"count", 2},   // 期望 count = 2。
        },                          // 期望的变量值。
        "方法、引用和普通函数",
        {"result=16.5 count=2"});   // 期望的 stdout 片段。
}
