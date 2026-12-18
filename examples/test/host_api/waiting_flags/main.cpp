// 例程：等待标志（手册“周期状态、故障和变量”）。
// 验证：WAIT 和带超时的 TILL 期间公开状态为 running，IsWaiting 与 IsTimedWaiting 置位；
// 到期后继续执行。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("waiting and timed waiting flags", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "compile fault");
        controller.HRAPL_StartBuffer(0);

        // 周期 1：执行 WAIT 5，开始定时等待。
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "WAIT keeps the public status running");
        acspl_test::expect(controller.HRAPL_IsWaiting(0), "WAIT should set IsWaiting");
        acspl_test::expect(controller.HRAPL_IsTimedWaiting(0), "WAIT should set IsTimedWaiting");
        acspl_test::expect(controller.HRAPL_GetSourceLine(0) == 3, "source line should be WAIT");

        // 到期后 WAIT 完成，下一周期执行 TILL。
        acspl_test::SimClock::advance_ms(5);
        controller.RT();
        acspl_test::expect(!controller.HRAPL_IsWaiting(0), "WAIT should have expired");
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "buffer continues after WAIT");

        // TILL 条件为假并带 10 ms 超时，同样置位两个等待标志。
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "TILL keeps the public status running");
        acspl_test::expect(controller.HRAPL_IsWaiting(0), "TILL should set IsWaiting");
        acspl_test::expect(controller.HRAPL_IsTimedWaiting(0),
            "TILL timeout should set IsTimedWaiting");
        acspl_test::expect(controller.HRAPL_GetSourceLine(0) == 4, "source line should be TILL");

        // 9 ms 后仍未超时。
        acspl_test::SimClock::advance_ms(9);
        controller.RT();
        acspl_test::expect(controller.HRAPL_IsWaiting(0), "TILL still waiting after 9 ms");
        // 再过 1 ms 超时，两个等待标志清除。
        acspl_test::SimClock::advance_ms(1);
        controller.RT();
        acspl_test::expect(!controller.HRAPL_IsWaiting(0), "TILL timeout should clear IsWaiting");
        acspl_test::expect(!controller.HRAPL_IsTimedWaiting(0),
            "TILL timeout should clear IsTimedWaiting");
        // 下一周期执行 STOP。
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled,
            "program should finish after timeout");
        acspl_test::expect(!controller.HRAPL_IsWaiting(0), "finished buffer is not waiting");
    });
}
