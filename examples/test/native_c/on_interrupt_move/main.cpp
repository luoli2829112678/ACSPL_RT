// 例程：原生 C 接口事件与自动例程（手册“生成的原生 C 接口”）。
// 验证：单轴 PTP 输出到 ctx.move；INTERRUPT 计入 ctx.interrupt_count；
// 正常结束后的 RT 调用仍扫描 ON 自动例程。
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
    ACSPL_Status status = ACSPL_RT(&ctx);
    if (status != ACSPL_RUNNING) return 2;
    if (ctx.move_count != 1) return 3;
    if (ctx.move.axis != 2 || ctx.move.target != 7.0) return 4;
    if (ctx.move.relative != 1 || ctx.move.has_velocity != 1 || ctx.move.velocity != 20.0) return 5;
    status = ACSPL_RT(&ctx);
    if (status != ACSPL_RUNNING) return 6;
    if (ctx.interrupt_count != 2) return 7;
    status = ACSPL_RT(&ctx);
    if (status != ACSPL_DONE) return 8;
    // 脚本正常结束后继续调用 RT，仍可扫描并触发 ON 自动例程。
    ctx.vars[ACSPL_VAR_READY] = 1;
    status = ACSPL_RT(&ctx);
    status = ACSPL_RT(&ctx);
    if (ctx.vars[ACSPL_VAR_COUNT] != 1) return 9;
    std::printf("native on count=%.0f\n", ctx.vars[ACSPL_VAR_COUNT]);
    return 0;
}

)driver",
        {"native on count=1"},
        "native PTP interrupt and ON");
}
