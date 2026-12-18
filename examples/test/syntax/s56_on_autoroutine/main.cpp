// 例程：ON 与自动例程 RET（手册 syntax-56）。
// 验证：顶层 ON 只在条件由假变真时触发，高电平持续不重复触发，RET 返回主程序位置。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("ON autoroutine rising edge", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        const auto fault = controller.HRAPL_GetFault(0);
        acspl_test::expect(fault.empty(), "compile fault: " + fault);
        controller.HRAPL_StartBuffer(0);
        // 主程序先执行到 STOP，ON 仍处于可扫描状态。
        acspl_test::run_until_stop(controller, 0, 10);
        acspl_test::check_variable(controller, 0, {"count", 0});

        // ready 由 0 变 1：触发自动例程，count++ 后下一周期执行 RET。
        controller.HRAPL_SetVariableValue(0, "ready", 1);
        controller.RT();
        controller.RT();
        acspl_test::check_variable(controller, 0, {"count", 1});

        // ready 保持为 1：不产生新的上升沿，count 不变。
        for (int i = 0; i < 3; ++i) controller.RT();
        acspl_test::check_variable(controller, 0, {"count", 1});

        // 先拉低再拉高：产生第二次上升沿，count 变为 2。
        controller.HRAPL_SetVariableValue(0, "ready", 0);
        controller.RT();
        controller.HRAPL_SetVariableValue(0, "ready", 1);
        controller.RT();
        controller.RT();
        acspl_test::check_variable(controller, 0, {"count", 2});
    });
}
