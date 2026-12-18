// 例程：TIME 时基（手册 syntax-55）。
// 验证：TIME 使用宿主单调时钟；同一执行单元内多次读取得到同一采样值。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("TIME base from host clock", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        const auto fault = controller.HRAPL_GetFault(0);
        acspl_test::expect(fault.empty(), "compile fault: " + fault);
        controller.HRAPL_StartBuffer(0);
        // 初始化时时钟原点为 0；首次 RT 前推进 5 ms。
        acspl_test::SimClock::advance_ms(5);
        controller.RT();
        // 同一行的两次 TIME 读取共用一个周期采样，值均为 5 ms。
        acspl_test::check_variable(controller, 0, {"elapsed", 5});
        acspl_test::check_variable(controller, 0, {"again", 5});
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled,
            "program should finish after STOP");
    });
}
