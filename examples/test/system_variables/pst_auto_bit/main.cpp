// 例程：PST #AUTO 位（手册“Buffer 状态字”表）。
// 验证：自动例程活动时 PST 额外置位 0x80，结束后恢复已编译状态。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("PST AUTO bit", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        const auto fault = controller.HRAPL_GetFault(0);
        acspl_test::expect(fault.empty(), "compile fault: " + fault);
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 10);
        // 触发 ON；自动例程执行 WAIT 5，此时 #AUTO 置位。
        controller.HRAPL_SetVariableValue(0, "ready", 1);
        controller.RT();
        const auto active = controller.HRAPL_GetProgramState(0);
        acspl_test::expect((active & 0x80u) != 0, "AUTO bit should be set, PST=" + std::to_string(active));
        acspl_test::expect((active & 0x03u) == 0x03u, "buffer should be running during ON, PST=" + std::to_string(active));
        // 推进 5 ms 让 WAIT 到期；随后执行 count++ 和 RET。
        acspl_test::SimClock::advance_ms(5);
        for (int i = 0; i < 4; ++i) controller.RT();
        acspl_test::check_variable(controller, 0, {"count", 1});
        const auto finished = controller.HRAPL_GetProgramState(0);
        acspl_test::expect((finished & 0x80u) == 0, "AUTO bit should clear after RET, PST=" + std::to_string(finished));
        acspl_test::expect(finished == 0x01u, "buffer should be compiled and stopped, PST=" + std::to_string(finished));
    });
}
