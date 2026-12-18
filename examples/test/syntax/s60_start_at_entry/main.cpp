// 例程：START 指定入口（手册 syntax-60）。
// 验证：脚本 START 1, Entry 在目标 Buffer 已编译且停止时，从 Entry 标签启动。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("START at label", [] {
        acspl_test::TempDir temp("start_label");
        const auto target = temp.path() / "target.pro";
        // 目标 Buffer 先执行起点的 STOP；Entry 标签行把 marker 写成 42。
        acspl_test::write_text_file(target, R"pro(! 目标 Buffer：主程序起点先 STOP，Entry 标签可被 START 选中。
INT marker
STOP
Entry: marker = 42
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
        acspl_test::check_variable(controller, 1, {"marker", 42});
    });
}
