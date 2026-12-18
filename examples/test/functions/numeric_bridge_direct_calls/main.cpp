// 例程：自定义数值桥接（手册“自定义数值桥接”）。
// 验证：脚本 FUNdemo1/2/3 与直接 C++ 调用 HRAPL_FunDemo1/2/3 返回相同结果。
#include "test_support.hpp"
#include "ACSPLHostFunctions.hpp"

int main()
{
    return acspl_test::run_case("custom numeric bridges", [] {
        // 先通过解释器运行脚本，验证编译器按名称和参数个数绑定桥接函数。
        {
            ACSPL controller;
            acspl_test::SimClock::reset();
            controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
            controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
            controller.HRAPL_CompileProject();
            const auto fault = controller.HRAPL_GetFault(0);
            acspl_test::expect(fault.empty(), "compile fault: " + fault);
            controller.HRAPL_StartBuffer(0);
            acspl_test::run_until_stop(controller, 0, 20);
            acspl_test::check_variable(controller, 0, {"a", 10});
            acspl_test::check_variable(controller, 0, {"b", 14});
            acspl_test::check_variable(controller, 0, {"c", 5});
        }
        // 再直接调用 C 链接桥接函数，零参数使用 nullptr。
        acspl_test::expect(HRAPL_FunDemo1(nullptr) == 10, "HRAPL_FunDemo1 should return 10");
        const double one[] = {7};
        acspl_test::expect(HRAPL_FunDemo2(one) == 14, "HRAPL_FunDemo2(7) should return 14");
        const double two[] = {9, 4};
        acspl_test::expect(HRAPL_FunDemo3(two) == 5, "HRAPL_FunDemo3(9,4) should return 5");
        // HRAPL_InvokeEnable 未绑定回调时走默认打印桥接并返回 0。
        std::string output;
        {
            acspl_test::Capture capture;
            const double axis[] = {0};
            acspl_test::expect(HRAPL_InvokeEnable(axis) == 0, "HRAPL_InvokeEnable(0) should return 0");
            output = capture.finish();
        }
        acspl_test::expect(acspl_test::contains(output, "ACSPL ENABLE 目标轴=[0]"),
            "default enable bridge output: " + output);
    });
}
