// 例程：原生 C 接口的多个上下文（手册“生成的原生 C 接口”）。
// 验证：同一份生成代码可创建多个 ACSPL_Context，变量互不影响，Init 只复位自己的上下文。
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
    ACSPL_Context a{};
    ACSPL_Context b{};
    ACSPL_Init(&a, nullptr, 0);
    ACSPL_Init(&b, nullptr, 0);
    a.vars[ACSPL_VAR_COUNTER] = 10;
    b.vars[ACSPL_VAR_COUNTER] = 20;
    ACSPL_RT(&a);
    ACSPL_RT(&b);
    if (a.vars[ACSPL_VAR_COUNTER] != 11) return 2;
    if (b.vars[ACSPL_VAR_COUNTER] != 21) return 3;
    // 重新初始化只复位自己的上下文。
    ACSPL_Init(&a, nullptr, 0);
    if (a.vars[ACSPL_VAR_COUNTER] != 0) return 4;
    if (b.vars[ACSPL_VAR_COUNTER] != 21) return 5;
    std::printf("native contexts independent\n");
    return 0;
}

)driver",
        {"native contexts independent"},
        "native multiple contexts");
}
