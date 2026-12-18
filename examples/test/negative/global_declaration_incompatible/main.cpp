// 例程：GLOBAL 声明不一致（负向回归）。
// 验证：多个 Buffer 链接同名 GLOBAL 时要求类型、尺寸和字符串容量一致；
// 不一致会记录编译故障，并阻止本批编译结果发布。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("incompatible GLOBAL declarations", [] {
        acspl_test::TempDir temp("global_link");
        const auto other = temp.path() / "other.pro";
        // 另一个 Buffer 把 shared 声明为 REAL，与 program.pro 中的 INT 不一致。
        acspl_test::write_text_file(other, "GLOBAL REAL shared\nSTOP\n");
        ACSPL controller;
        controller.HRAPL_Initialize();
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_AddBuffer(1, other.u8string());
        controller.HRAPL_CompileProject();
        const auto fault = controller.HRAPL_GetFault(1);
        acspl_test::expect(acspl_test::contains(fault, "incompatible GLOBAL declarations for SHARED"),
            "link fault should mention SHARED: " + fault);
        // 批量编译失败，0 号 Buffer 不应发布新的编译结果。
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::not_compiled,
            "buffer 0 should stay uncompiled after a failed batch");
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(),
            "buffer 0 should not record the link fault");
    });
}
