// 例程：初始化与空工程（手册“对象与编译”）。
// 验证：构造后 RT 返回空表；空工程编译报告“add a buffer file first”；
// Initialize 拒绝 0 上限并清空 Buffer、诊断和状态。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("initialize and empty project", [] {
        ACSPL controller;
        // 仅构造的控制器还没有 Buffer，RT 返回空状态表。
        acspl_test::expect(controller.RT().empty(), "fresh controller RT should be empty");
        // 空工程显式编译时把错误记录为工程级编译故障，可用任意编号查询。
        controller.HRAPL_CompileProject();
        const auto empty_fault = controller.HRAPL_GetFault(0);
        acspl_test::expect(!empty_fault.empty()
                && acspl_test::contains(empty_fault, "add a buffer file first"),
            "empty compile fault: " + empty_fault);
        // HRAPL_Initialize 的词法单元上限必须大于 0。
        acspl_test::expect_throws<std::invalid_argument>([&] {
            controller.HRAPL_Initialize(0);
        }, "zero token limit");

        // 正常初始化后编译并运行脚本。
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        const auto fault = controller.HRAPL_GetFault(0);
        acspl_test::expect(fault.empty(), "compile fault: " + fault);
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 10);
        acspl_test::check_variable(controller, 0, {"value", 1});
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled,
            "buffer should be compiled and stopped");

        // 再次初始化会清空 Buffer、诊断和状态表。
        controller.HRAPL_Initialize();
        acspl_test::expect(controller.RT().empty(), "RT after Initialize should be empty");
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::not_compiled,
            "buffer should be removed by Initialize");
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "diagnostics should be cleared");
        acspl_test::expect(controller.HRAPL_GetProgramState(0) == 0,
            "PST of an unregistered buffer should be 0");
        // 未注册编号的断点查询抛出 std::out_of_range。
        acspl_test::expect_throws<std::out_of_range>([&] {
            (void)controller.HRAPL_GetBreakpoints(0);
        }, "breakpoints of unregistered buffer");
    });
}
