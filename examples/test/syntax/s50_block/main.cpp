// 例程：BLOCK 与 END（手册 syntax-50）。
// 验证：整个 BLOCK 是一个执行单元，一次 RT 内完成两次赋值并写回结果。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("BLOCK executes in one cycle", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        const auto fault = controller.HRAPL_GetFault(0);
        acspl_test::expect(fault.empty(), "compile fault: " + fault);
        controller.HRAPL_StartBuffer(0);
        // 第一周期执行整个 BLOCK：n = 2，随后 n = n + 3 = 5。
        const auto& first = controller.RT();
        acspl_test::expect(first.at(0) == ACSPL::Status::running, "program should still be running after BLOCK");
        acspl_test::check_variable(controller, 0, {"n", 5});
        // 第二周期执行 STOP。
        const auto& second = controller.RT();
        acspl_test::expect(second.at(0) == ACSPL::Status::compiled, "program should finish after STOP");
    });
}
