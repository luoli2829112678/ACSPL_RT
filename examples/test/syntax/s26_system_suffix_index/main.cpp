// 例程：系统数组后缀索引（手册 syntax-26）。
// 验证内容：FPOS0 与 FPOS(0) 两种写法都读取 0 号轴并调用宿主占位入口。
// 预期结果：两种写法都返回默认值 0。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"pos", 0},   // 期望 pos = 0。
        },                          // 期望的变量值。
        "系统数组后缀索引",
        {"ACSPL FPOS 目标轴=[0] 读取值=0"});   // 期望的 stdout 片段。
}
