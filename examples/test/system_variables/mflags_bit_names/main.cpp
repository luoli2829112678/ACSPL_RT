// 例程：MFLAGS 位名（手册“MFLAGS 位名”表）。
// 验证：32 个命名位都映射到正确的位号 0～31。
#include "test_support.hpp"

int main()
{
    // 运行 program.pro，检查每种命名位都被写入口以对应位号打印。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 同目录脚本。
        {},                       // MFLAGS 读取始终为 0，不检查变量。
        "MFLAGS named bits",        // 测试标题。
        {"HRAPL MFLAGS(0).0 = 1", "HRAPL MFLAGS(0).1 = 1", "HRAPL MFLAGS(0).2 = 1", "HRAPL MFLAGS(0).3 = 1", "HRAPL MFLAGS(0).4 = 1", "HRAPL MFLAGS(0).5 = 1", "HRAPL MFLAGS(0).6 = 1", "HRAPL MFLAGS(0).7 = 1", "HRAPL MFLAGS(0).8 = 1", "HRAPL MFLAGS(0).9 = 1", "HRAPL MFLAGS(0).10 = 1", "HRAPL MFLAGS(0).11 = 1", "HRAPL MFLAGS(0).12 = 1", "HRAPL MFLAGS(0).13 = 1", "HRAPL MFLAGS(0).14 = 1", "HRAPL MFLAGS(0).15 = 1", "HRAPL MFLAGS(0).16 = 1", "HRAPL MFLAGS(0).17 = 1", "HRAPL MFLAGS(0).18 = 1", "HRAPL MFLAGS(0).19 = 1", "HRAPL MFLAGS(0).20 = 1", "HRAPL MFLAGS(0).21 = 1", "HRAPL MFLAGS(0).22 = 1", "HRAPL MFLAGS(0).23 = 1", "HRAPL MFLAGS(0).24 = 1", "HRAPL MFLAGS(0).25 = 1", "HRAPL MFLAGS(0).26 = 1", "HRAPL MFLAGS(0).27 = 1", "HRAPL MFLAGS(0).28 = 1", "HRAPL MFLAGS(0).29 = 1", "HRAPL MFLAGS(0).30 = 1", "HRAPL MFLAGS(0).31 = 1"});      // 32 条写入日志。
}
