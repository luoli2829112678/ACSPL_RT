// 例程：原生 C 接口缺少 STOP（手册“生成的原生 C 接口”）。
// 验证：执行到末尾且未执行 STOP 时返回 ACSPL_FAULT，错误码为 ACSPL_MISSING_STOP（3114）。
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
    // 最后一行执行完成后立即到达程序末尾，同一次调用就返回 3114。
    const ACSPL_Status status = ACSPL_RT(&ctx);
    if (status != ACSPL_FAULT) return 2;
    if (ctx.vars[ACSPL_VAR_VALUE] != 1) return 3;
    if (ctx.error != ACSPL_MISSING_STOP) return 4;
    std::printf("native missing stop ok\n");
    return 0;
}

)driver",
        {"native missing stop ok"},
        "native missing STOP");
}
