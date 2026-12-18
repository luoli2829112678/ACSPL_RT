// 例程：源码编码与词法预算（手册 syntax-11）。
// 验证：能读取带 UTF-8 BOM 与 CRLF 的源码；默认 128 词法单元上限拒绝超长行并给出行号；
// 显式把上限调到 256 后同一脚本编译运行成功。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("source encoding and token budget", [] {
        // 第一次使用默认上限 128：第 3 行超过预算，应得到包含行号的编译故障。
        {
            ACSPL controller;
            controller.HRAPL_Initialize();
            controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
            controller.HRAPL_CompileProject();
            const auto fault = controller.HRAPL_GetFault(0);
            acspl_test::expect(acspl_test::contains(fault, "line 3:"),
                "fault should point at line 3: " + fault);
            acspl_test::expect(acspl_test::contains(fault, "line exceeds configured token budget"),
                "fault should mention token budget: " + fault);
        }
        // 第二次把上限提高到 256：BOM 被忽略、CRLF 被兼容，29 次自增后 a 为 30。
        {
            ACSPL controller;
            acspl_test::SimClock::reset();
            controller.HRAPL_Initialize(256, acspl_test::SimClock::read);
            controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
            controller.HRAPL_CompileProject();
            const auto fault = controller.HRAPL_GetFault(0);
            acspl_test::expect(fault.empty(), "unexpected compile fault: " + fault);
            controller.HRAPL_StartBuffer(0);
            acspl_test::run_until_stop(controller, 0, 20);
            acspl_test::check_variable(controller, 0, {"a", 30});
        }
    });
}
