// 例程：函数可见性与 D-Buffer 全局函数（手册 syntax-71）。
// 验证：D-Buffer 中定义的普通函数和 FASTCALL 可被普通 Buffer 直接调用。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("D-Buffer global functions", [] {
        acspl_test::TempDir temp("dbuffer_functions");
        const auto dbuf = temp.path() / "shared.dbuf";
        // D-Buffer 定义普通函数 twice 和 FASTCALL triple。
        acspl_test::write_text_file(dbuf, R"dbuf(! 公共函数：普通函数与单周期 FASTCALL。
INT twice(INT n) {
    RET n * 2
}
INT FASTCALL triple(INT n) {
    RET n * 3
}
)dbuf");
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddDBuffer(dbuf.u8string());
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        const auto fault = controller.HRAPL_GetFault(0);
        acspl_test::expect(fault.empty(), "compile fault: " + fault);
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 50);
        acspl_test::check_variable(controller, 0, {"result", 6});
        acspl_test::check_variable(controller, 0, {"fastResult", 12});
    });
}
