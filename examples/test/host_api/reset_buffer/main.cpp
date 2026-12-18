// 例程：HRAPL_ResetBuffer（手册“周期状态、故障和变量”）。
// 验证：停止并取消编译，丢弃局部变量，保留源码快照和断点；之后可按需重新编译。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("reset buffer", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_SetBreakpoint(0, 2);
        acspl_test::expect(controller.HRAPL_GetBreakpoints(0) == std::vector<std::size_t>{2},
            "breakpoint should be stored before compile");
        controller.HRAPL_CompileProject();
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "compile fault");
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 10);
        acspl_test::check_variable(controller, 0, {"value", 1});

        // ResetBuffer 丢弃编译结果和局部变量，但保留源码与断点。
        controller.HRAPL_ResetBuffer(0);
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::not_compiled,
            "reset should cancel compilation");
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "reset should clear diagnostics");
        acspl_test::expect(controller.HRAPL_GetSourceLine(0) == 0,
            "reset should discard execution position");
        acspl_test::expect(controller.HRAPL_GetBreakpoints(0) == std::vector<std::size_t>{2},
            "reset should keep breakpoints");
        // 源码快照仍在，按需重新编译后局部变量从初值开始，value 重新为 1。
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 10);
        acspl_test::check_variable(controller, 0, {"value", 1});

        // 运行中的 Buffer 重置后回到未编译状态。
        controller.HRAPL_StartBuffer(0);
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "buffer should be running before reset");
        controller.HRAPL_ResetBuffer(0);
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::not_compiled,
            "reset should stop and discard a running buffer");
    });
}
