// 例程：CTIME 周期时间（手册 系统变量表）。
// 验证内容：读取默认 1 ms，允许写入 0.2、0.25、0.5、1，写入不改变读取值。
// 预期结果：写入打印请求，读取仍为 1 ms。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"period", 1},   // 期望 period = 1。
        },                          // 期望的变量值。
        "CTIME 周期时间",
        {"HRAPL CTIME = 0.5 ms", "HRAPL CTIME -> 1 ms"});   // 期望的 stdout 片段。
}
