// 例程：终端持久全局变量（手册 syntax-21）。
// 验证：HRAPL_DeclareGlobal 登记的 GLOBAL 声明对后续编译可见，并在同一控制器内保留数值。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("host-declared global", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        // 模拟终端登记一行全局声明，初值为 6。
        controller.HRAPL_DeclareGlobal("GLOBAL INT serialNumber = 6");
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        const auto fault = controller.HRAPL_GetFault(0);
        acspl_test::expect(fault.empty(), "compile fault: " + fault);
        // 第一次运行：value 读取 6，serialNumber 自增为 7。
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 20);
        acspl_test::check_variable(controller, 0, {"value", 6});
        acspl_test::check_variable(controller, 0, {"serialNumber", 7});
        // 第二次运行：value 读取 7，serialNumber 自增为 8，证明值在 STOP 后保留。
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 20);
        acspl_test::check_variable(controller, 0, {"value", 7});
        acspl_test::check_variable(controller, 0, {"serialNumber", 8});
    });
}
