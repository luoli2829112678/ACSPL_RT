// 例程：CLI --dbuffer 选项（手册“命令行”）。
// 验证：check 和 run 都能附加 --dbuffer 加载公共声明；未加载时引用共享变量编译失败。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("CLI dbuffer option", [] {
        acspl_test::TempDir temp("cli_dbuffer");
        const auto dbuf = temp.path() / "shared.dbuf";
        acspl_test::write_text_file(dbuf, "GLOBAL INT shared = 21\nSTOP\n");
        // 带 --dbuffer 的 check 成功。
        const auto check = acspl_test::call_cli(
            {"check", ACSPL_TEST_SCRIPT, "--dbuffer", dbuf.u8string()});
        acspl_test::expect(check.code == 0, "check with dbuffer: " + check.output);
        // 带 --dbuffer 的 run 成功并输出 RESULT=42。
        const auto run = acspl_test::call_cli(
            {"run", ACSPL_TEST_SCRIPT, "--dbuffer", dbuf.u8string()});
        acspl_test::expect(run.code == 0, "run with dbuffer: " + run.output);
        acspl_test::expect(acspl_test::contains(run.output, "RESULT=42"),
            "run output with dbuffer: " + run.output);
        // 不加载共享声明时 shared 未知，check 失败。
        const auto bare = acspl_test::call_cli({"check", ACSPL_TEST_SCRIPT});
        acspl_test::expect(bare.code == 1, "check without dbuffer should fail: " + bare.output);
        acspl_test::expect(acspl_test::contains(bare.output, "unknown variable"),
            "bare check output: " + bare.output);
    });
}
