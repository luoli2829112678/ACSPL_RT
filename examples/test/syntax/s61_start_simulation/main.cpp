// 例程：START/s 模拟开关（手册 syntax-61）。
// 验证：START/s 从目标脚本起点执行 ACSPL 语句；/s 不改变 ACSPL 程序语义。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("START/s simulation switch", [] {
        acspl_test::TempDir temp("start_s");
        const auto target = temp.path() / "target.pro";
        // 目标 Buffer 起点把 marker 写成 77。
        acspl_test::write_text_file(target, R"pro(! 目标 Buffer 起点赋值。
INT marker
marker = 77
STOP
)pro");
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_AddBuffer(1, target.u8string());
        controller.HRAPL_CompileProject();
        for (unsigned id : {0u, 1u}) {
            const auto fault = controller.HRAPL_GetFault(id);
            acspl_test::expect(fault.empty(), "compile fault: " + fault);
        }
        // 只启动 Buffer 0；Buffer 1 保持已编译且停止，满足 START/s 的目标条件。
        controller.HRAPL_StartBuffer(0);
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
        acspl_test::check_variable(controller, 1, {"marker", 77});
    });
}
