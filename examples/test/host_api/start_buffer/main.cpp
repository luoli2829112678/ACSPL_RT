// 例程：StartBuffer 与按需编译（手册“运行、单步与断点”）。
// 验证：启动未编译 Buffer 会先编译；运行中再次启动抛出异常；
// 停止后再次启动保留变量并重新执行。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("StartBuffer on demand", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        acspl_test::expect_throws<std::out_of_range>([&] {
            controller.HRAPL_StartBuffer(9);
        }, "start unregistered buffer");
        // 尚未显式编译，StartBuffer 按需编译并进入运行状态。
        controller.HRAPL_StartBuffer(0);
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "buffer should start running");
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "on-demand compile should succeed");
        acspl_test::expect_throws<std::logic_error>([&] {
            controller.HRAPL_StartBuffer(0);
        }, "start already running buffer");
        acspl_test::run_until_stop(controller, 0, 10);
        acspl_test::check_variable(controller, 0, {"value", 1});
        // 第二次启动：本地变量保留，value 自增为 2。
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 10);
        acspl_test::check_variable(controller, 0, {"value", 2});
    });
}
