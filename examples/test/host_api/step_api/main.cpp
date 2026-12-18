// 例程：StepBuffer 与 StepProject（手册“运行、单步与断点”）。
// 验证：停止时首次单步定位首行并挂起；每次 RT 推进一个执行单元；
// 运行中的单步请求被拒绝；StepProject 对全部 Buffer 生效。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("step API", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "compile fault");

        // 停止时首次单步：定位首行并挂起，尚未执行任何语句。
        controller.HRAPL_StepBuffer(0);
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::suspended,
            "first step should suspend");
        acspl_test::expect(controller.HRAPL_GetSourceLine(0) == 0, "no line executed yet");
        acspl_test::expect(!controller.HRAPL_IsWaiting(0), "step is not a wait");
        acspl_test::expect(!controller.HRAPL_GetBreakpointPosition(0).has_value(),
            "step suspension is not a breakpoint");

        // 每次 RT 执行一个普通源码行。
        controller.HRAPL_StepBuffer(0);  // 在挂起状态下再次请求单步，下一周期执行一个单元。
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::suspended,
            "step should suspend again after one line");
        acspl_test::expect(controller.HRAPL_GetSourceLine(0) == 2, "first executable line is 2");
        acspl_test::check_variable(controller, 0, {"n", 1});
        controller.HRAPL_StepBuffer(0);
        controller.RT();
        acspl_test::check_variable(controller, 0, {"n", 2});
        controller.HRAPL_StepBuffer(0);
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled,
            "stepping the STOP line should finish the buffer");
        acspl_test::check_variable(controller, 0, {"n", 2});

        // 运行中的 Buffer 拒绝单步请求。
        controller.HRAPL_StartBuffer(0);
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "buffer should be running");
        acspl_test::expect_throws<std::logic_error>([&] {
            controller.HRAPL_StepProject({0});
        }, "step while running");
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "rejected step leaves the buffer running");
        controller.HRAPL_StopBuffer(0);

        // 默认空列表的 StepProject 对全部 Buffer 生效。
        controller.HRAPL_StepProject();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::suspended,
            "StepProject should suspend the buffer after restarting it");
        acspl_test::expect(controller.HRAPL_GetSourceLine(0) == 0,
            "StepProject restart resets the last source line");
        controller.HRAPL_StepProject();
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::suspended,
            "one RT executes one step");
        acspl_test::check_variable(controller, 0, {"n", 3});
    });
}
