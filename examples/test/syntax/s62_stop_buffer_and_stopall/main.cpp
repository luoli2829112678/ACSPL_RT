// 例程：STOP 带 Buffer 编号与 STOPALL（手册 syntax-62）。
// 验证：STOP 1 只停止 1 号 Buffer，STOPALL 停止其余全部 Buffer 并停止自身。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("STOP buffer number and STOPALL", [] {
        acspl_test::TempDir temp("stopall");
        const auto loop = temp.path() / "loop.pro";
        // 两个工作 Buffer 都运行无限递增循环，直到被 STOP 或 STOPALL 停止。
        acspl_test::write_text_file(loop, R"pro(! 无限循环，供其他 Buffer 停止。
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
        controller.HRAPL_AddBuffer(2, loop.u8string());
        controller.HRAPL_CompileProject();
        for (unsigned id : {0u, 1u, 2u}) {
            const auto fault = controller.HRAPL_GetFault(id);
            acspl_test::expect(fault.empty(), "compile fault: " + fault);
        }
        controller.HRAPL_StartProject();
        for (unsigned cycle = 0; cycle < 4; ++cycle) {
            acspl_test::SimClock::advance_ms(1);
            const auto& statuses = controller.RT();
            for (unsigned id : {0u, 1u, 2u}) {
                const auto fault = controller.HRAPL_GetFault(id);
                acspl_test::expect(fault.empty(), "runtime fault: " + fault);
            }
            if (cycle == 1) {
                // 第 2 周期：Buffer 0 执行 STOP 1，1 号停止，2 号仍在运行。
                acspl_test::expect(statuses.at(1) == ACSPL::Status::compiled,
                    "STOP 1 should stop buffer 1");
                acspl_test::expect(statuses.at(2) == ACSPL::Status::running,
                    "STOP 1 should not stop buffer 2");
            }
            if (cycle == 3) {
                // 第 4 周期：Buffer 0 执行 STOPALL，所有 Buffer 都被停止。
                acspl_test::expect(statuses.at(0) == ACSPL::Status::compiled
                        && statuses.at(1) == ACSPL::Status::compiled
                        && statuses.at(2) == ACSPL::Status::compiled,
                    "STOPALL should stop every buffer");
            }
        }
    });
}
