// 例程：TIME 时钟起点（手册“TIME 时基”）。
// 验证：C++ 类接口的 TIME 起点为控制器创建或 HRAPL_Initialize，测量使用宿主时钟。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("TIME origin reset", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "compile fault");
        controller.HRAPL_StartBuffer(0);
        // 初始化后推进 7 ms，脚本读取 TIME 得到 7。
        acspl_test::SimClock::advance_ms(7);
        controller.RT();
        acspl_test::check_variable(controller, 0, {"elapsed", 7});
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled,
            "first run should finish");

        // 再次 Initialize 重置时钟起点：此时时钟已走过 17 ms，推进 3 ms 后 TIME 应为 3。
        acspl_test::SimClock::advance_ms(10);
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "recompile fault");
        controller.HRAPL_StartBuffer(0);
        acspl_test::SimClock::advance_ms(3);
        controller.RT();
        acspl_test::check_variable(controller, 0, {"elapsed", 3});
    });
}
