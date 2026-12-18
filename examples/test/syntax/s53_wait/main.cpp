// 例程：WAIT 延时（手册 syntax-53）。
// 验证：WAIT 首次求值后记录截止时间，后续 RT 轮询；到期前保持 running 和等待标志。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("WAIT delay with simulated clock", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        const auto fault = controller.HRAPL_GetFault(0);
        acspl_test::expect(fault.empty(), "compile fault: " + fault);
        controller.HRAPL_StartBuffer(0);

        // 周期 1：执行 beginTime = TIME，时刻为 0 ms。
        controller.RT();
        acspl_test::check_variable(controller, 0, {"beginTime", 0});

        // 周期 2：推进到 19 ms 后首次执行 WAIT 20，记录截止时间。
        acspl_test::SimClock::advance_ms(19);
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "WAIT should keep the buffer running");
        acspl_test::expect(controller.HRAPL_IsWaiting(0), "WAIT should set the waiting flag");
        acspl_test::expect(controller.HRAPL_IsTimedWaiting(0), "WAIT should arm a timer");
        acspl_test::expect(controller.HRAPL_GetSourceLine(0) == 4, "source line should be WAIT");

        // 周期 3：只过了 10 ms，仍在等待。
        acspl_test::SimClock::advance_ms(10);
        controller.RT();
        acspl_test::expect(controller.HRAPL_IsWaiting(0), "still waiting after 10 ms of 20 ms");

        // 周期 4：累计 20 ms，WAIT 到期并推进到下一行。
        acspl_test::SimClock::advance_ms(10);
        controller.RT();
        acspl_test::expect(!controller.HRAPL_IsWaiting(0), "WAIT should expire after 20 ms");
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "buffer should continue after WAIT");

        // 周期 5：执行 endTime = TIME，当前为 39 ms。
        controller.RT();
        // 周期 6：STOP。
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled,
            "program should finish after WAIT");
        acspl_test::check_variable(controller, 0, {"endTime", 39});
    });
}
