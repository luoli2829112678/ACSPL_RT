// 例程：CLI 检查、解释执行与原生代码（手册 syntax-77）。
// 验证：check 检查语法，run 解释执行，compile 生成 acspl.cpp 和 acspl.h。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("CLI check run and compile", [] {
        // check 只检查语法，输出可执行行数和变量数。
        const auto check = acspl_test::call_cli({"check", ACSPL_TEST_SCRIPT});
        acspl_test::expect(check.code == 0, "check failed:\n" + check.output);
        acspl_test::expect(acspl_test::contains(check.output, "OK:"), "check output: " + check.output);
        // run 解释执行；--set 在启动前写入 ready=1，使 TILL 条件成立。
        const auto run = acspl_test::call_cli({"run", ACSPL_TEST_SCRIPT, "--set", "ready=1"});
        acspl_test::expect(run.code == 0, "run failed:\n" + run.output);
        acspl_test::expect(acspl_test::contains(run.output, "POS=100"), "run output: " + run.output);
        // compile 生成原生 C++ 源码和头文件。
        acspl_test::TempDir temp("cli_compile");
        const auto generated = temp.path() / "generated";
        const auto compile = acspl_test::call_cli({"compile", ACSPL_TEST_SCRIPT, generated.u8string()});
        acspl_test::expect(compile.code == 0, "compile failed:\n" + compile.output);
        acspl_test::expect(std::filesystem::exists(generated / "acspl.cpp"),
            "compile should write acspl.cpp");
        acspl_test::expect(std::filesystem::exists(generated / "acspl.h"),
            "compile should write acspl.h");
    });
}
