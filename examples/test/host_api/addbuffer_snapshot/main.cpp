// 例程：AddBuffer 与源码快照（手册“对象与编译”）。
// 验证：文件读取失败和重复编号被拒绝；注册后修改磁盘文件不影响已加载快照；
// RT 状态表只包含已注册编号。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("AddBuffer and source snapshot", [] {
        acspl_test::TempDir temp("addbuffer");
        const auto snapshot = temp.path() / "snapshot.pro";
        // 临时脚本先写入 value = 1，注册后再改写成 value = 9。
        acspl_test::write_text_file(snapshot, "INT value\nvalue = 1\nSTOP\n");

        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        // 文件读取失败时注册表保持原样。
        acspl_test::expect_throws<std::exception>([&] {
            controller.HRAPL_AddBuffer(9, "acspl_file_that_does_not_exist.pro");
        }, "missing script file");
        acspl_test::expect(controller.HRAPL_GetStatus(9) == ACSPL::Status::not_compiled,
            "failed AddBuffer should not register the buffer");
        // 正常注册并拒绝重复编号。
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        acspl_test::expect_throws<std::invalid_argument>([&] {
            controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        }, "duplicate buffer id");
        controller.HRAPL_AddBuffer(2, snapshot.u8string());
        // 注册完成后修改磁盘上的源码，Buffer 仍应使用加载时的快照。
        acspl_test::write_text_file(snapshot, "INT value\nvalue = 9\nSTOP\n");
        // 状态表按编号包含所有已注册 Buffer，且不含未注册的 9。
        const auto& table = controller.RT();
        acspl_test::expect(table.size() == 2 && table.count(0) == 1 && table.count(2) == 1
                && table.count(9) == 0,
            "RT table should contain only registered buffers");
        controller.HRAPL_CompileProject();
        for (unsigned id : {0u, 2u}) {
            const auto fault = controller.HRAPL_GetFault(id);
            acspl_test::expect(fault.empty(), "compile fault: " + fault);
        }
        controller.HRAPL_StartBuffer(2);
        acspl_test::run_until_stop(controller, 2, 10);
        // 如果读取了修改后的文件应为 9；快照语义要求仍为 1。
        acspl_test::check_variable(controller, 2, {"value", 1});
    });
}
