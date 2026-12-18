// 例程：跨 Buffer 源码与原生上下文边界（手册 syntax-78）。
// 验证：C++ 宿主每周期调用一次 RT() 统一调度多个 Buffer，匹配的 GLOBAL 共享存储；
// 先执行的 Buffer 对共享变量的修改在本轮后执行的 Buffer 可见。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("cross-buffer GLOBAL visibility in one RT", [] {
        acspl_test::TempDir temp("cross_buffer");
        const auto reader = temp.path() / "reader.pro";
        acspl_test::write_text_file(reader, R"pro(! 1 号 Buffer：读取 0 号 Buffer 本轮已更新的共享计数。
GLOBAL INT sharedCounter
INT seen
seen = sharedCounter
STOP
)pro");
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_AddBuffer(1, reader.u8string());
        controller.HRAPL_CompileProject();
        for (unsigned id : {0u, 1u}) {
            const auto fault = controller.HRAPL_GetFault(id);
            acspl_test::expect(fault.empty(), "compile fault: " + fault);
        }
        controller.HRAPL_StartProject();
        bool done = false;
        for (unsigned cycle = 0; cycle < 30 && !done; ++cycle) {
            acspl_test::SimClock::advance_ms(1);
            const auto& statuses = controller.RT();
            done = statuses.at(0) == ACSPL::Status::compiled
                && statuses.at(1) == ACSPL::Status::compiled;
        }
        acspl_test::expect(done, "both buffers should finish");
        // 0 号先执行 sharedCounter++，同一周期 1 号读取到 1。
        acspl_test::check_variable(controller, 1, {"seen", 1});
        acspl_test::check_variable(controller, 0, {"sharedCounter", 1});
    });
}
