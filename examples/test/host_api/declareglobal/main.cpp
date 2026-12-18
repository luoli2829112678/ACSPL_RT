// 例程：HRAPL_DeclareGlobal（手册“终端持久全局变量”）。
// 验证：只接受一行 GLOBAL 声明；登记后编译可见且值保留；Initialize 后声明被清除。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("HRAPL_DeclareGlobal", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        // 非 GLOBAL 或多行声明在登记阶段就抛出 std::invalid_argument。
        acspl_test::expect_throws<std::invalid_argument>([&] {
            controller.HRAPL_DeclareGlobal("INT x");
        }, "non-GLOBAL declaration");
        acspl_test::expect_throws<std::invalid_argument>([&] {
            controller.HRAPL_DeclareGlobal("GLOBAL INT x\nGLOBAL INT y");
        }, "multi-line declaration");
        controller.HRAPL_DeclareGlobal("GLOBAL INT serialNumber = 6");
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        auto fault = controller.HRAPL_GetFault(0);
        acspl_test::expect(fault.empty(), "compile fault: " + fault);
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 10);
        acspl_test::check_variable(controller, 0, {"value", 6});
        // 第二次运行读取自增后的全局值 7。
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 10);
        acspl_test::check_variable(controller, 0, {"value", 7});

        // Initialize 清除终端声明的全局变量；重新编译时报未知变量。
        controller.HRAPL_Initialize();
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        const auto unknown = controller.HRAPL_GetFault(0);
        acspl_test::expect(acspl_test::contains(unknown, "unknown variable"),
            "declaration should be gone after Initialize: " + unknown);
        // 重新登记后编译恢复。
        controller.HRAPL_DeclareGlobal("GLOBAL INT serialNumber = 6");
        controller.HRAPL_CompileProject();
        fault = controller.HRAPL_GetFault(0);
        acspl_test::expect(fault.empty(), "recompile fault: " + fault);
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 10);
        acspl_test::check_variable(controller, 0, {"value", 6});
    });
}
