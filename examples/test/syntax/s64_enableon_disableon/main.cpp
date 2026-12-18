// 例程：ENABLEON 与 DISABLEON（手册 syntax-64）。
// 验证：按编号和无参两种写法都只控制 ON 自动例程的触发，不影响主程序 STOP；
// 禁用期间 ready 保持高电平不会触发，重新启用后产生一次上升沿触发。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("ENABLEON and DISABLEON", [] {
        acspl_test::TempDir temp("enableon");
        const auto autoroutine = temp.path() / "autoroutine.pro";
        acspl_test::write_text_file(autoroutine, R"pro(! 1 号 Buffer：主程序立即结束，ON 在 ready 上升沿计数。
INT ready, count
STOP
ON ready = 1
    count++
RET
)pro");
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_AddBuffer(1, autoroutine.u8string());
        controller.HRAPL_CompileProject();
        for (unsigned id : {0u, 1u}) {
            const auto fault = controller.HRAPL_GetFault(id);
            acspl_test::expect(fault.empty(), "compile fault: " + fault);
        }
        controller.HRAPL_StartProject();

        // 周期 1：Buffer 0 执行 DISABLEON (1)，Buffer 1 执行 STOP。
        controller.RT();
        acspl_test::check_variable(controller, 1, {"count", 0});
        // 周期 2：Buffer 0 执行无参 DISABLEON（对全部 Buffer 生效）。
        controller.RT();
        // 将 ready 置 1 并启动 WAIT；禁用期间不触发 ON。
        controller.HRAPL_SetVariableValue(1, "ready", 1);
        controller.RT();  // Buffer 0 执行 WAIT 5
        acspl_test::SimClock::advance_ms(6);
        controller.RT();  // WAIT 到期
        acspl_test::expect(controller.HRAPL_GetVariableValue(1, "count") == 0,
            "disabled autoroutine must not trigger");
        // 周期 5：ENABLEON (1) 重新启用，ready 保持高电平，产生上升沿触发。
        controller.RT();
        controller.RT();  // 执行 RET，自动例程返回。
        controller.RT();  // Buffer 0 执行 STOP。
        acspl_test::check_variable(controller, 1, {"count", 1});

        // 拉低 ready 再拉高，产生第二个上升沿。
        controller.HRAPL_SetVariableValue(1, "ready", 0);
        controller.RT();
        controller.HRAPL_SetVariableValue(1, "ready", 1);
        controller.RT();
        controller.RT();
        acspl_test::check_variable(controller, 1, {"count", 2});
    });
}
