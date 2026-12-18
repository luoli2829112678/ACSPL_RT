// 例程：GLOBAL 数值和字符串（手册 syntax-19）。
// 验证：两个 Buffer 声明同名的 GLOBAL 数值和字符串后，共享同一份存储。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("shared GLOBAL values", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        // 两个 Buffer 使用同一个脚本，各自把共享计数加一并写入共享字符串。
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_AddBuffer(1, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        for (unsigned id : {0u, 1u}) {
            const auto fault = controller.HRAPL_GetFault(id);
            acspl_test::expect(fault.empty(), "compile fault: " + fault);
        }
        controller.HRAPL_StartProject();
        bool done = false;
        for (unsigned cycle = 0; cycle < 50 && !done; ++cycle) {
            acspl_test::SimClock::advance_ms(1);
            const auto& statuses = controller.RT();
            for (unsigned id : {0u, 1u}) {
                const auto fault = controller.HRAPL_GetFault(id);
                acspl_test::expect(fault.empty(), "runtime fault: " + fault);
            }
            done = statuses.at(0) == ACSPL::Status::compiled
                && statuses.at(1) == ACSPL::Status::compiled;
        }
        acspl_test::expect(done, "both buffers should finish");
        // 两个 Buffer 各执行一次 sharedCounter = sharedCounter + 1，最终共享计数为 2。
        acspl_test::check_variable(controller, 0, {"sharedCounter", 2});
        acspl_test::check_variable(controller, 1, {"sharedCounter", 2});
        // 字符串 state 由两个 Buffer 共享；各自比较 state = "ok" 得到 1。
        acspl_test::check_variable(controller, 0, {"stateOk", 1});
        acspl_test::check_variable(controller, 1, {"stateOk", 1});
    });
}
