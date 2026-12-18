// 例程：原生 C 接口基础（手册“生成的原生 C 接口”）。
// 验证：ACSPL_Init 初始化上下文；ACSPL_RT 每周期推进；宿主写 ctx.vars 后 TILL 继续；
// STOP 返回 ACSPL_DONE。
#include "test_support.hpp"

int main()
{
    return acspl_test::check_native(
        ACSPL_TEST_SCRIPT,          // 被生成的原生脚本。
        R"driver(
#include "acspl.h"
#include <cstdio>

int main()
{
    ACSPL_Context ctx{};
    ACSPL_Init(&ctx, nullptr, 0);
    for (int cycle = 0; cycle < 8; ++cycle) {
        if (cycle == 2) ctx.vars[ACSPL_VAR_READY] = 1;
        const ACSPL_Status status = ACSPL_RT(&ctx);
        if (status == ACSPL_FAULT) return 2;
        if (status == ACSPL_DONE) {
            if (ctx.vars[ACSPL_VAR_POS] != 100) return 3;
            std::printf("native done pos=%.0f\n", ctx.vars[ACSPL_VAR_POS]);
            return 0;
        }
    }
    return 4;
}
)driver",  // 由下方替换为完整驱动源码。
        {"native done pos=100"},    // 驱动输出必须包含的文本。
        "native C interface basic");// 测试标题。
}
