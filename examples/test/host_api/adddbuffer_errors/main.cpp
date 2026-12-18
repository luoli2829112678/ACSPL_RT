// 例程：AddDBuffer 的错误路径（手册“对象与编译”）。
// 验证：重复加载、编译后再加载、文件缺失都会抛出异常；D-Buffer 语法错误在编译时报告；
// 正常加载后普通 Buffer 可使用公共声明。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("AddDBuffer error handling", [] {
        acspl_test::TempDir temp("adddbuffer");
        const auto dbuf = temp.path() / "shared.dbuf";
        const auto bad = temp.path() / "bad.dbuf";
        const auto simple = temp.path() / "simple.pro";
        acspl_test::write_text_file(dbuf, "GLOBAL INT shared = 5\nSTOP\n");
        // 普通 Buffer 不允许在 D-Buffer 中直接声明，因此 bad.dbuf 编译会报错。
        acspl_test::write_text_file(bad, "INT bad\n");
        acspl_test::write_text_file(simple, "INT value\nvalue = 1\nSTOP\n");

        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddDBuffer(dbuf.u8string());
        acspl_test::expect_throws<std::invalid_argument>([&] {
            controller.HRAPL_AddDBuffer(dbuf.u8string());
        }, "duplicate D-Buffer");
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        const auto fault = controller.HRAPL_GetFault(0);
        acspl_test::expect(fault.empty(), "compile fault: " + fault);
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 10);
        acspl_test::check_variable(controller, 0, {"result", 5});

        // 文件缺失时 AddDBuffer 抛出异常。
        acspl_test::expect_throws<std::exception>([] {
            ACSPL other;
            other.HRAPL_Initialize();
            other.HRAPL_AddDBuffer("acspl_missing.dbuf");
        }, "missing D-Buffer file");

        // D-Buffer 语法错误在后续编译时通过 HRAPL_GetFault 报告。
        {
            ACSPL broken;
            broken.HRAPL_Initialize();
            broken.HRAPL_AddDBuffer(bad.u8string());
            broken.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
            broken.HRAPL_CompileProject();
            const auto dbuffer_fault = broken.HRAPL_GetFault(0);
            acspl_test::expect(acspl_test::contains(dbuffer_fault, "D-Buffer"),
                "compile should report the D-Buffer fault: " + dbuffer_fault);
            acspl_test::expect(broken.HRAPL_GetStatus(0) == ACSPL::Status::not_compiled,
                "failed compile should leave the buffer uncompiled");
        }

        // 工程已经编译后再加载 D-Buffer 抛出 std::logic_error。
        {
            ACSPL compiled;
            compiled.HRAPL_Initialize();
            compiled.HRAPL_AddBuffer(0, simple.u8string());
            compiled.HRAPL_CompileProject();
            acspl_test::expect(compiled.HRAPL_GetFault(0).empty(), "simple buffer should compile");
            acspl_test::expect_throws<std::logic_error>([&] {
                compiled.HRAPL_AddDBuffer(dbuf.u8string());
            }, "AddDBuffer after compile");
        }
    });
}
