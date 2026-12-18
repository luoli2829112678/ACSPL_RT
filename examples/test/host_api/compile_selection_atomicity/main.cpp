// 例程：编译范围与批量原子性（手册“对象与编译”）。
// 验证：按列表编译、重复/乱序编号、空列表编译全部；失败保留旧结果；
// 运行中的 Buffer 编译被拒绝；未知编号记录工程级故障且不改变状态。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("compile selection and atomicity", [] {
        acspl_test::TempDir temp("compile");
        const auto valid1 = temp.path() / "valid1.pro";
        const auto valid3 = temp.path() / "valid3.pro";
        const auto bad = temp.path() / "bad.pro";
        acspl_test::write_text_file(valid1, "INT value\nvalue = 2\nSTOP\n");
        acspl_test::write_text_file(valid3, "INT value\nvalue = 3\nSTOP\n");
        acspl_test::write_text_file(bad, "INT value\nvalue = missing\nSTOP\n");

        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_AddBuffer(1, valid1.u8string());
        controller.HRAPL_AddBuffer(3, valid3.u8string());
        // 乱序并重复的列表只处理一次，未选项保持未编译。
        controller.HRAPL_CompileProject({3, 1, 1});
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::compiled,
            "buffer 1 should be compiled");
        acspl_test::expect(controller.HRAPL_GetStatus(3) == ACSPL::Status::compiled,
            "buffer 3 should be compiled");
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::not_compiled,
            "buffer 0 should stay uncompiled");
        // 省略参数编译全部。
        controller.HRAPL_CompileProject();
        for (unsigned id : {0u, 1u, 3u}) {
            const auto fault = controller.HRAPL_GetFault(id);
            acspl_test::expect(fault.empty(), "compile fault: " + fault);
            acspl_test::expect(controller.HRAPL_GetStatus(id) == ACSPL::Status::compiled,
                "all buffers should be compiled");
        }
        // 先运行 0 号得到 value = 1。
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 10);
        acspl_test::check_variable(controller, 0, {"value", 1});
        // 登记一个编译失败的 Buffer，然后批量编译 {0, 2}；整批失败后旧结果和变量保留。
        controller.HRAPL_AddBuffer(2, bad.u8string());
        controller.HRAPL_CompileProject({0, 2});
        const auto bad_fault = controller.HRAPL_GetFault(2);
        acspl_test::expect(acspl_test::contains(bad_fault, "line 2:")
                && acspl_test::contains(bad_fault, "unknown variable"),
            "bad buffer fault: " + bad_fault);
        acspl_test::expect(controller.HRAPL_GetStatus(2) == ACSPL::Status::not_compiled,
            "bad buffer should stay uncompiled");
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(),
            "buffer 0 should not inherit the batch fault");
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled,
            "buffer 0 should keep its old compiled program");
        acspl_test::check_variable(controller, 0, {"value", 1});
        // 运行中的 Buffer 编译请求会记录故障，不改变运行状态。
        controller.HRAPL_StartBuffer(1);
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::running,
            "buffer 1 should be running");
        controller.HRAPL_CompileBuffer(1);
        const auto running_fault = controller.HRAPL_GetFault(1);
        acspl_test::expect(acspl_test::contains(running_fault, "stop the buffer first"),
            "compile while running fault: " + running_fault);
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::running,
            "failed compile must not stop the running buffer");
        controller.HRAPL_StopBuffer(1);

        // 未知编号：编译接口记录故障，其他 Buffer 不变化。
        ACSPL unknown;
        unknown.HRAPL_Initialize();
        unknown.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        unknown.HRAPL_CompileProject({0, 99});
        const auto unknown_fault = unknown.HRAPL_GetFault(99);
        acspl_test::expect(acspl_test::contains(unknown_fault, "unknown buffer: 99"),
            "unknown buffer compile fault: " + unknown_fault);
        acspl_test::expect(unknown.HRAPL_GetStatus(0) == ACSPL::Status::not_compiled,
            "valid selected buffer should not be compiled after unknown-id failure");
    });
}
