// 例程：词法单元上限（手册“源码编码与词法预算”和“对象与编译”）。
// 验证：仅构造对象时上限为 512；HRAPL_Initialize() 默认 128；显式设置 256 后长行可编译运行。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("token limits", [] {
        // 仅构造对象：默认上限 512，长行可通过。
        {
            ACSPL controller;
            controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
            controller.HRAPL_CompileProject();
            acspl_test::expect(controller.HRAPL_GetFault(0).empty(),
                "constructor default limit 512 should accept the line");
        }
        // Initialize 默认 128：同一脚本编译失败并报告行号。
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
        // 显式上限 256：编译并通过 29 次自增得到 a = 30。
        {
            ACSPL controller;
            acspl_test::SimClock::reset();
            controller.HRAPL_Initialize(256, acspl_test::SimClock::read);
            controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
            controller.HRAPL_CompileProject();
            acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "explicit 256 should compile");
            controller.HRAPL_StartBuffer(0);
            acspl_test::run_until_stop(controller, 0, 10);
            acspl_test::check_variable(controller, 0, {"a", 30});
        }
    });
}
