// 例程：断点与调试（手册“运行、单步与断点”）。
// 验证：断点增删查、行号校验、普通启动忽略断点、调试启动命中断点、
// 断点挂起时 PST 为 0x07、单步越过断点后恢复执行。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("breakpoints and debug", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        acspl_test::expect(controller.HRAPL_GetBreakpoints(0).empty(),
            "new buffer should have no breakpoints");
        controller.HRAPL_SetBreakpoint(0, 3);
        controller.HRAPL_SetBreakpoint(0, 5);
        controller.HRAPL_SetBreakpoint(0, 3);
        acspl_test::expect_throws<std::invalid_argument>([&] {
            controller.HRAPL_SetBreakpoint(0, 0);
        }, "breakpoint at line 0");
        acspl_test::expect_throws<std::invalid_argument>([&] {
            controller.HRAPL_SetBreakpoint(0, 6);
        }, "breakpoint past last line");
        acspl_test::expect(controller.HRAPL_GetBreakpoints(0) == std::vector<std::size_t>{3, 5},
            "breakpoints should be sorted and unique");
        controller.HRAPL_ClearBreakpoint(0, 5);
        acspl_test::expect(controller.HRAPL_GetBreakpoints(0) == std::vector<std::size_t>{3},
            "cleared breakpoint should be removed");

        controller.HRAPL_CompileProject();
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "compile fault");
        // 普通启动不启用断点，直接执行到 STOP。
        controller.HRAPL_StartBuffer(0);
        for (int i = 0; i < 8 && controller.HRAPL_GetStatus(0) != ACSPL::Status::compiled; ++i)
            controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled,
            "normal start should ignore breakpoints and reach STOP");
        acspl_test::check_variable(controller, 0, {"a", 6});
        acspl_test::check_variable(controller, 0, {"b", 3});

        // 清空两个变量，便于确认调试运行从首行重新开始。
        controller.HRAPL_SetVariableValue(0, "a", 0);
        controller.HRAPL_SetVariableValue(0, "b", 0);
        // 调试启动：第 2 行执行后在第 3 行前命中。
        controller.HRAPL_DebugBuffer(0);
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "debug start should resume running");
        controller.RT();
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::suspended,
            "breakpoint hit should suspend");
        acspl_test::expect(controller.HRAPL_GetBreakpointPosition(0)
                == std::optional<std::size_t>{3}, "breakpoint position should be line 3");
        acspl_test::expect(controller.HRAPL_GetSourceLine(0) == 2,
            "last executed line before the breakpoint should be 2");
        acspl_test::expect(controller.HRAPL_GetProgramState(0) == 0x07u,
            "suspended PST should be 0x07");
        // 挂起期间继续 RT 不推进。
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetSourceLine(0) == 2,
            "suspended buffer must not advance");
        acspl_test::check_variable(controller, 0, {"b", 0});

        // 单步越过断点一次。
        controller.HRAPL_StepBuffer(0);
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::suspended,
            "step should suspend after one unit");
        acspl_test::expect(!controller.HRAPL_GetBreakpointPosition(0).has_value(),
            "step suspension is not a breakpoint hit");
        acspl_test::expect(controller.HRAPL_GetSourceLine(0) == 3,
            "step should execute line 3");
        acspl_test::check_variable(controller, 0, {"b", 3});
        controller.HRAPL_ResumeBuffer(0);
        controller.RT();
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled,
            "resumed buffer should reach STOP");
        acspl_test::check_variable(controller, 0, {"a", 6});
    });
}
