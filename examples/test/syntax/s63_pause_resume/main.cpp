// 例程：PAUSE 与 RESUME（手册 syntax-63）。
// 验证：脚本 PAUSE 1 挂起目标 Buffer，WAIT 之后 RESUME 1 使其从原位置继续。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("PAUSE and RESUME from scripts", [] {
        acspl_test::TempDir temp("pause_resume");
        const auto loop = temp.path() / "loop.pro";
        // 目标 Buffer 无限递增 ticks。
        acspl_test::write_text_file(loop, R"pro(! 目标 Buffer：无限递增 ticks。
INT ticks
WHILE ticks >= 0
    ticks++
END
STOP
)pro");
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_AddBuffer(1, loop.u8string());
        controller.HRAPL_CompileProject();
        for (unsigned id : {0u, 1u}) {
            const auto fault = controller.HRAPL_GetFault(id);
            acspl_test::expect(fault.empty(), "compile fault: " + fault);
        }
        controller.HRAPL_StartProject();

        // 周期 1（0 ms）：Buffer 0 执行 PAUSE 1，1 号 Buffer 被挂起。
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::suspended,
            "PAUSE 1 should suspend buffer 1");

        // 周期 2（5 ms）：Buffer 0 执行 WAIT 10，开始计时；1 号保持挂起。
        acspl_test::SimClock::advance_ms(5);
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::suspended,
            "buffer 1 stays suspended during WAIT");

        // 周期 3（10 ms）：WAIT 尚未到期。
        acspl_test::SimClock::advance_ms(5);
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::suspended,
            "buffer 1 still suspended");

        // 周期 4（15 ms）：WAIT 到期，推进到 RESUME 行。
        acspl_test::SimClock::advance_ms(5);
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
            "buffer 0 continues after WAIT");

        // 周期 5：Buffer 0 执行 RESUME 1；同一周期 1 号 Buffer 恢复执行。
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::running,
            "RESUME 1 should resume buffer 1");
        // 再运行一个周期，确认 1 号 Buffer 确实推进了 ticks。
        controller.RT();
        const double ticks = controller.HRAPL_GetVariableValue(1, "ticks");
        acspl_test::expect(ticks > 0, "resumed buffer should execute loop body");
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled,
            "buffer 0 should reach STOP");
    });
}
