// 例程：TILL 条件等待及超时（手册 syntax-54）。
// 验证：TILL 条件为假时保持 running 和等待标志，带超时的等待在 20 ms 后继续。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("TILL timeout with simulated clock", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        const auto fault = controller.HRAPL_GetFault(0);
        acspl_test::expect(fault.empty(), "compile fault: " + fault);
        controller.HRAPL_StartBuffer(0);

        // 周期 1：ready 为 0，TILL 开始 20 ms 超时计时。
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "TILL should keep the buffer running");
        acspl_test::expect(controller.HRAPL_IsWaiting(0), "TILL should set the waiting flag");
        acspl_test::expect(controller.HRAPL_IsTimedWaiting(0), "TILL timeout should arm a timer");
        acspl_test::expect(controller.HRAPL_GetSourceLine(0) == 4, "source line should be TILL");

        // 周期 2：推进到 19 ms，仍未超时。
        acspl_test::SimClock::advance_ms(19);
        controller.RT();
        acspl_test::expect(controller.HRAPL_IsWaiting(0), "still waiting after 19 ms");

        // 周期 3：推进到 20 ms，超时后继续，下一周期执行 elapsed = TIME。
        acspl_test::SimClock::advance_ms(1);
        controller.RT();
        acspl_test::expect(!controller.HRAPL_IsWaiting(0), "TILL timeout should fire at 20 ms");
        controller.RT();
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled,
            "program should finish after timeout");
        acspl_test::check_variable(controller, 0, {"elapsed", 20});
    });
}
