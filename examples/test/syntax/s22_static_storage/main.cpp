// 例程：STATIC 持久存储（手册 syntax-22）。
// 验证：D-Buffer 的 GLOBAL STATIC 在同一控制器对象中经停止、取消编译和重新编译后保持。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("persistent GLOBAL STATIC", [] {
        acspl_test::TempDir temp("static");
        const auto dbuf = temp.path() / "shared.dbuf";
        // 公共声明文件只含一个持久计数 starts，初值 10。
        acspl_test::write_text_file(dbuf, R"dbuf(! D-Buffer 中的持久存储。
GLOBAL STATIC INT starts = 10
STOP
)dbuf");
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddDBuffer(dbuf.u8string());
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        const auto fault = controller.HRAPL_GetFault(0);
        acspl_test::expect(fault.empty(), "compile fault: " + fault);
        // 第一次运行后 starts = 11。
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 20);
        acspl_test::check_variable(controller, 0, {"starts", 11});
        // 取消编译（#SR）后重新编译；持久存储应保留，再运行得到 12。
        controller.HRAPL_ResetBuffer(0);
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::not_compiled,
            "reset should discard the compiled program");
        controller.HRAPL_CompileBuffer(0);
        const auto second_fault = controller.HRAPL_GetFault(0);
        acspl_test::expect(second_fault.empty(), "recompile fault: " + second_fault);
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 20);
        acspl_test::check_variable(controller, 0, {"starts", 12});
    });
}
