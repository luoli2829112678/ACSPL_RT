// 例程：完整轴控脚本（手册 轴控指令和宿主桥接）。
// 验证内容：读取轴反馈、计算相对位移，并在 IF 分支中使能 0 号轴后提交相对 PTP。
// 预期结果：脚本提交 0 号轴使能请求，以及相对位移 7、速度 20 的 PTP 请求。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {
            {"count", 1},   // 期望 count = 1。
            {"feedback", 0},   // 期望 feedback = 0。
            {"travel", 7},   // 期望 travel = 7。
        },                          // 期望的变量值。
        "完整轴控脚本",
        {"ACSPL FPOS 目标轴=[0] 读取值=0", "ACSPL ENABLE 目标轴=[0]", "ACSPL PTP/r/v 目标轴=[0]", "目标位移=[7]", "指定速度=是 速度=20"});   // 期望的 stdout 片段。
}
