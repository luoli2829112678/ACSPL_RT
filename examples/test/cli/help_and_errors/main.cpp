// 例程：CLI 帮助与错误处理（手册“命令行”）。
// 验证：--help 输出用法；缺参数返回 1；未知模式、未知选项和缺失文件报告错误。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("CLI help and errors", [] {
        const auto help = acspl_test::call_cli({"--help"});
        acspl_test::expect(help.code == 0, "--help should exit with 0: " + help.output);
        acspl_test::expect(acspl_test::contains(help.output, "HRAPL_Test check"),
            "--help output: " + help.output);
        // 参数不足时打印用法并返回 1。
        const auto no_args = acspl_test::call_cli({});
        acspl_test::expect(no_args.code == 1, "no args should exit with 1");
        acspl_test::expect(acspl_test::contains(no_args.output, "HRAPL_Test check"),
            "no-args output: " + no_args.output);
        // 未知模式。
        const auto bad_mode = acspl_test::call_cli({"frobnicate", ACSPL_TEST_SCRIPT});
        acspl_test::expect(bad_mode.code == 1, "unknown mode should exit with 1");
        acspl_test::expect(acspl_test::contains(bad_mode.output, "unknown mode"),
            "unknown mode output: " + bad_mode.output);
        // 未知选项。
        const auto bad_option = acspl_test::call_cli(
            {"check", ACSPL_TEST_SCRIPT, "--unknown-option", "1"});
        acspl_test::expect(bad_option.code == 1, "unknown option should exit with 1");
        acspl_test::expect(acspl_test::contains(bad_option.output, "unknown option"),
            "unknown option output: " + bad_option.output);
        // 源文件不存在。
        const auto missing = acspl_test::call_cli({"check", "acspl_missing_source.pro"});
        acspl_test::expect(missing.code == 1, "missing source should exit with 1");
        acspl_test::expect(acspl_test::contains(missing.output, "cannot open"),
            "missing source output: " + missing.output);
        // 非正词法上限。
        const auto zero_tokens = acspl_test::call_cli(
            {"check", ACSPL_TEST_SCRIPT, "--max-line-tokens", "0"});
        acspl_test::expect(zero_tokens.code == 1, "zero token limit should exit with 1");
        acspl_test::expect(acspl_test::contains(zero_tokens.output, "expected positive integer"),
            "zero token output: " + zero_tokens.output);
    });
}
