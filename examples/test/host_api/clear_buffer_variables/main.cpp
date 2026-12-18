// 例程：HRAPL_ClearBufferVariables（手册“周期状态、故障和变量”）。
// 验证：只清零已编译且停止的 Buffer 的局部变量和局部数组，共享 GLOBAL 保留；
// 运行中或未编译时调用会抛出异常。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("clear buffer variables", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "compile fault");
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 30);
        // 第一次运行：phase=1 分支设置局部变量、数组和共享全局变量。
        acspl_test::check_variable(controller, 0, {"localValue", 5});
        acspl_test::check_variable(controller, 0, {"shared", 5});
        acspl_test::check_variable(controller, 0, {"phase", 1});

        // 清零局部存储；共享 GLOBAL 保留为 5。
        controller.HRAPL_ClearBufferVariables(0);
        acspl_test::expect_value(controller.HRAPL_GetVariableValue(0, "localValue"), 0, 1e-12,
            "local after clear");
        acspl_test::expect_value(controller.HRAPL_GetVariableValue(0, "phase"), 0, 1e-12,
            "phase after clear");
        acspl_test::expect_value(controller.HRAPL_GetVariableValue(0, "shared"), 5, 1e-12,
            "shared GLOBAL should survive clear");
        // 用宿主写入 phase=1，第二次运行读取已被清零的数组 arr(0)，结果应为 0。
        controller.HRAPL_SetVariableValue(0, "phase", 1);
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 20);
        acspl_test::expect_value(controller.HRAPL_GetVariableValue(0, "result"), 0, 1e-12,
            "local array should be cleared");
        acspl_test::expect_value(controller.HRAPL_GetVariableValue(0, "shared"), 5, 1e-12,
            "shared GLOBAL should still be 5");

        // 运行中的 Buffer 不允许清零局部变量。
        controller.HRAPL_StartBuffer(0);
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "buffer should be running");
        acspl_test::expect_throws<std::logic_error>([&] {
            controller.HRAPL_ClearBufferVariables(0);
        }, "clear while running");
        controller.HRAPL_StopBuffer(0);

        // 未编译的 Buffer 同样不能清零。
        {
            ACSPL fresh;
            fresh.HRAPL_Initialize();
            fresh.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
            acspl_test::expect_throws<std::logic_error>([&] {
                fresh.HRAPL_ClearBufferVariables(0);
            }, "clear before compile");
        }
    });
}
