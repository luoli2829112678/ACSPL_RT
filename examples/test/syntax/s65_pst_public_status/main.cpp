// 例程：公共 Buffer 状态与 PST（手册 syntax-65）。
// 验证：1 号 Buffer 的脚本用 PST(0) 读取被暂停的 0 号 Buffer 的 COMPILED、RUN、SUSPEND 位。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("PST of a suspended buffer", [] {
        acspl_test::TempDir temp("pst");
        const auto worker = temp.path() / "worker.pro";
        acspl_test::write_text_file(worker, R"pro(! 0 号 Buffer：无限循环，供宿主暂停。
INT ticks
WHILE ticks >= 0
    ticks++
END
STOP
)pro");
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, worker.u8string());
        controller.HRAPL_AddBuffer(1, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        for (unsigned id : {0u, 1u}) {
            const auto fault = controller.HRAPL_GetFault(id);
            acspl_test::expect(fault.empty(), "compile fault: " + fault);
        }
        controller.HRAPL_StartBuffer(0);
        controller.RT();
        controller.HRAPL_PauseBuffer(0);
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::suspended,
            "buffer 0 should be suspended");
        // 启动 1 号 Buffer 查询 0 号的 PST 位；未知编号 99 读 0。
        controller.HRAPL_StartBuffer(1);
        acspl_test::run_until_stop(controller, 1, 20,
            [](unsigned, ACSPL&) { acspl_test::SimClock::advance_ms(1); });
        acspl_test::check_variable(controller, 1, {"paused", 1});
        acspl_test::check_variable(controller, 1, {"running", 1});
        acspl_test::check_variable(controller, 1, {"compiled", 1});
        acspl_test::check_variable(controller, 1, {"missing", 0});
        acspl_test::expect(controller.HRAPL_GetProgramState(0) == 0x07u,
            "suspended PST should be 0x07");
    });
}
