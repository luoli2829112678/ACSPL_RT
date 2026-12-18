// 例程：无超时的 TILL（手册“TILL 条件等待及超时”）。
// 验证：无超时 TILL 只置位 IsWaiting 而不置位 IsTimedWaiting；宿主写入变量后继续。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("TILL without timeout", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "compile fault");
        controller.HRAPL_StartBuffer(0);
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "TILL should keep status running");
        acspl_test::expect(controller.HRAPL_IsWaiting(0), "TILL should set IsWaiting");
        acspl_test::expect(!controller.HRAPL_IsTimedWaiting(0),
            "TILL without timeout must not set IsTimedWaiting");
        acspl_test::expect(controller.HRAPL_GetSourceLine(0) == 3,
            "TILL is on line 3");
        // 宿主写入 ready=1，下一周期条件成立并继续。
        controller.HRAPL_SetVariableValue(0, "ready", 1);
        controller.RT();
        acspl_test::expect(!controller.HRAPL_IsWaiting(0), "TILL condition should be satisfied");
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "buffer advances after TILL");
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled,
            "program should finish");
    });
}
