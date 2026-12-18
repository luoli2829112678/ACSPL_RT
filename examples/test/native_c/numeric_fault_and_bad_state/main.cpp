// 例程：原生 C 接口故障与初始化校验（手册“生成的原生 C 接口”）。
// 验证：除零返回 ACSPL_FAULT / ACSPL_NUMERIC 并指向出错的命令行；
// ACSPL_RT(nullptr) 返回 ACSPL_FAULT；非零预算没有时钟时报告 ACSPL_BAD_STATE。
#include "test_support.hpp"

int main()
{
    return acspl_test::check_native(
        ACSPL_TEST_SCRIPT,
        R"driver(
#include "acspl.h"
#include <cstdio>

int main()
{
    ACSPL_Context ctx{};
    ACSPL_Init(&ctx, nullptr, 0);
    const ACSPL_Status status = ACSPL_RT(&ctx);
    if (status != ACSPL_FAULT) return 2;
    if (ctx.error != ACSPL_NUMERIC) return 3;
    if (ctx.source_line != 4) return 4;
    if (ACSPL_RT(nullptr) != ACSPL_FAULT) return 5;
    // 非零预算必须提供时钟，否则初始化记录 ACSPL_BAD_STATE。
    ACSPL_Context bad{};
    ACSPL_Init(&bad, nullptr, 1);
    if (bad.status != ACSPL_FAULT) return 6;
    if (bad.error != ACSPL_BAD_STATE) return 7;
    std::printf("native numeric fault ok\n");
    return 0;
}

)driver",
        {"native numeric fault ok"},
        "native numeric fault and bad state");
}
