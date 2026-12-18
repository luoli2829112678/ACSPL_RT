// 例程：JERK 系统变量（手册 系统变量表）。
// 验证内容：按轴号读写 REAL 类型的 JERK，写入只打印，读取默认 0。
// 预期结果：写入请求被打印，读取默认值为 0。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"value", 0},   // 期望 value = 0。
        },                          // 期望的变量值。
        "JERK 系统变量",
        {"HRAPL JERK(0) = 500", "HRAPL JERK(0) -> 0"});   // 期望的 stdout 片段。
}
