// 例程：PauseBuffer、ResumeBuffer、StopBuffer（手册“运行、单步与断点”）。
// 验证：运行中暂停保留执行位置；挂起期间 RT 不推进；恢复后从原位置继续；
// 停止取消执行并保留变量。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("pause resume stop buffer", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "compile fault");
        controller.HRAPL_StartBuffer(0);
        for (int i = 0; i < 4; ++i) controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "buffer should still be running");
        const double before = controller.HRAPL_GetVariableValue(0, "ticks");
        const auto line_before = controller.HRAPL_GetSourceLine(0);
        acspl_test::expect(before > 0, "loop should have advanced before pause");

        // 暂停后状态为 suspended，位置和变量保持不变。
        controller.HRAPL_PauseBuffer(0);
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::suspended,
            "PauseBuffer should suspend");
        controller.RT();
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::suspended,
            "suspended buffer stays suspended across RT");
        acspl_test::expect(controller.HRAPL_GetSourceLine(0) == line_before,
            "suspended buffer must not advance its source line");
        acspl_test::expect(controller.HRAPL_GetVariableValue(0, "ticks") == before,
            "suspended buffer must not modify variables");

        // 恢复后从原位置继续执行。
        controller.HRAPL_ResumeBuffer(0);
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "ResumeBuffer should resume");
        for (int i = 0; i < 6; ++i) controller.RT();
        acspl_test::expect(controller.HRAPL_GetVariableValue(0, "ticks") > before,
            "resumed buffer should continue the loop");
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "infinite loop should still be running");

        // 停止保留变量和编译结果。
        const double stopped = controller.HRAPL_GetVariableValue(0, "ticks");
        controller.HRAPL_StopBuffer(0);
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled,
            "StopBuffer should stop the buffer");
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "stop should not create a fault");
        acspl_test::expect(controller.HRAPL_GetVariableValue(0, "ticks") == stopped,
            "stopped buffer should keep local variables");
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled,
            "stopped buffer should not run");
        // 对停止项暂停/恢复是无操作，不改变状态。
        controller.HRAPL_PauseBuffer(0);
        controller.HRAPL_ResumeBuffer(0);
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled,
            "pause/resume on stopped buffer should be no-ops");
    });
}
