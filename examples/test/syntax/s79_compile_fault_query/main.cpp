// 例程：宿主编译错误查询（手册 syntax-79）。
// 验证：编译失败后用 HRAPL_GetFault 读取 Buffer 编号、路径、源码行和原因；
// 无故障时返回空字符串。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("compile fault query", [] {
        ACSPL controller;
        controller.HRAPL_Initialize();
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        const auto fault = controller.HRAPL_GetFault(0);
        acspl_test::expect(!fault.empty(), "compile should fail for the unknown variable");
        acspl_test::expect(acspl_test::contains(fault, "Buffer 0 ("),
            "fault should identify buffer 0: " + fault);
        acspl_test::expect(acspl_test::contains(fault, "line 3:"),
            "fault should identify line 3: " + fault);
        acspl_test::expect(acspl_test::contains(fault, "unknown variable"),
            "fault should include the reason: " + fault);
        // 未注册的编号同样可以查询；此工程没有针对它的故障。
        acspl_test::expect(controller.HRAPL_GetFault(9).empty(),
            "unrelated buffer id should have no fault");
    });
}
