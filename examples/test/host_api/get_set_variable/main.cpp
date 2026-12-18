// 例程：HRAPL_GetVariableValue / SetVariableValue（手册“周期状态、故障和变量”）。
// 验证：变量名大小写不敏感；可读数值常量；数组和字符串不可通过数值接口读写；
// INT 宿主写入向零截断并检查 32 位范围；常量和未知名称不可写。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("get and set host variables", [] {
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_CompileProject();
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "compile fault");
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 20);

        // 大小写不敏感地读取数值变量和数值常量。
        acspl_test::expect_value(controller.HRAPL_GetVariableValue(0, "i"), 3, 1e-12, "i");
        acspl_test::expect_value(controller.HRAPL_GetVariableValue(0, "I"), 3, 1e-12, "I");
        acspl_test::expect_value(controller.HRAPL_GetVariableValue(0, "r"), 2.5, 1e-12, "r");
        acspl_test::expect_value(controller.HRAPL_GetVariableValue(0, "n"), 5, 1e-12, "N constant");
        acspl_test::expect_value(controller.HRAPL_GetVariableValue(0, "g"), 4, 1e-12, "g");
        // 数组和字符串没有对应的宿主数值读法。
        acspl_test::expect_throws<std::exception>([&] {
            (void)controller.HRAPL_GetVariableValue(0, "arr");
        }, "read array");
        acspl_test::expect_throws<std::exception>([&] {
            (void)controller.HRAPL_GetVariableValue(0, "s");
        }, "read string");
        acspl_test::expect_throws<std::exception>([&] {
            (void)controller.HRAPL_GetVariableValue(0, "noSuchVariable");
        }, "read unknown");

        // 写入 REAL 和 INT；INT 写入向零截断。
        controller.HRAPL_SetVariableValue(0, "r", 7.25);
        acspl_test::expect_value(controller.HRAPL_GetVariableValue(0, "r"), 7.25, 1e-12, "r after set");
        controller.HRAPL_SetVariableValue(0, "i", 3.9);
        acspl_test::expect_value(controller.HRAPL_GetVariableValue(0, "i"), 3, 1e-12,
            "INT host write truncates toward zero");
        controller.HRAPL_SetVariableValue(0, "i", -3.9);
        acspl_test::expect_value(controller.HRAPL_GetVariableValue(0, "i"), -3, 1e-12,
            "negative INT host write truncates toward zero");
        // 常量、数组、字符串、未知名称和越界 INT 值都不可写。
        acspl_test::expect_throws<std::exception>([&] {
            controller.HRAPL_SetVariableValue(0, "N", 1);
        }, "write constant");
        acspl_test::expect_throws<std::exception>([&] {
            controller.HRAPL_SetVariableValue(0, "arr", 1);
        }, "write array");
        acspl_test::expect_throws<std::exception>([&] {
            controller.HRAPL_SetVariableValue(0, "s", 1);
        }, "write string");
        acspl_test::expect_throws<std::exception>([&] {
            controller.HRAPL_SetVariableValue(0, "noSuchVariable", 1);
        }, "write unknown");
        acspl_test::expect_throws<std::exception>([&] {
            controller.HRAPL_SetVariableValue(0, "i", 2147483648.0);
        }, "write INT out of range");
    });
}
