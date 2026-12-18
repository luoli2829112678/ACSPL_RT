// 例程：INTERRUPT 宿主事件（手册 syntax-59）。
// 验证：解释器按周期统计 INTERRUPT 执行次数，同一周期的两条指令累加为 2。
#include "test_support.hpp"

int main()
{
    // 通过 CLI run 显示每周期的 INTERRUPT 计数；C++ RT 状态表不包含该计数。
    return acspl_test::check_cli(
        "INTERRUPT host event",
        {"run", ACSPL_TEST_SCRIPT, "--max-ticks", "10"},   // 解释执行，限制最大周期数。
        0,                                                  // 脚本以 STOP 正常完成。
        {"line=2 RUNNING INTERRUPT count=2", "DONE"});      // 首个周期统计 2 次，随后结束。
}
