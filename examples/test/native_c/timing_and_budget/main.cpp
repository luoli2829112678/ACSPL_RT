// 例程：原生 C 接口的时钟与预算（手册“生成的原生 C 接口”）。
// 验证：WAIT 和 TIME 使用宿主传入的时钟；last_ns/peak_ns 记录耗时；
// 超过 budget_ns 时返回 ACSPL_FAULT / ACSPL_OVERRUN。
#include "test_support.hpp"

int main()
{
    return acspl_test::check_native(
        ACSPL_TEST_SCRIPT,
        R"driver(
#include "acspl.h"
#include <cstdint>
#include <cstdio>

static std::uint64_t now_ns = 0;

static std::uint64_t Clock()
{
    now_ns += 1000000; // 每次读取时钟推进 1 ms。
    return now_ns;
}

int main()
{
    ACSPL_Context ctx{};
    ACSPL_Init(&ctx, Clock, 0);
    ACSPL_Status status = ACSPL_RUNNING;
    int cycles = 0;
    while (cycles++ < 200) {
        status = ACSPL_RT(&ctx);
        if (status == ACSPL_DONE || status == ACSPL_FAULT) break;
    }
    if (status != ACSPL_DONE) return 2;
    if (ctx.vars[ACSPL_VAR_READY] != 1) return 3;
    if (ctx.vars[ACSPL_VAR_ENDTIME] - ctx.vars[ACSPL_VAR_STARTTIME] < 10) return 4;
    if (ctx.peak_ns == 0 || ctx.last_ns == 0) return 5;
    // 预算 1 ns 小于一次调用的实际耗时，返回 ACSPL_OVERRUN。
    ACSPL_Context limited{};
    ACSPL_Init(&limited, Clock, 1);
    const ACSPL_Status limited_status = ACSPL_RT(&limited);
    if (limited_status != ACSPL_FAULT) return 6;
    if (limited.error != ACSPL_OVERRUN) return 7;
    std::printf("native timing ok\n");
    return 0;
}

)driver",
        {"native timing ok"},
        "native timing and budget");
}
