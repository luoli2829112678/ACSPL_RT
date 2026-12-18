// 例程：CLI run 退出码（手册“命令行”）。
// 验证：等待输入退出码 2；--set 写入后完成退出码 0；达到周期上限退出码 3；
// 无效选项退出码 1。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("CLI run exit codes", [] {
        // 无定时器的 TILL 保持等待，run 返回 2。
        const auto waiting = acspl_test::call_cli({"run", ACSPL_TEST_SCRIPT});
        acspl_test::expect(waiting.code == 2, "waiting run should exit with 2: " + waiting.output);
        acspl_test::expect(acspl_test::contains(waiting.output, "WAITING"),
            "waiting run should print WAITING: " + waiting.output);
        // --set ready=1 在启动前写入变量，脚本完成。
        const auto done = acspl_test::call_cli({"run", ACSPL_TEST_SCRIPT, "--set", "ready=1"});
        acspl_test::expect(done.code == 0, "completed run should exit with 0: " + done.output);
        acspl_test::expect(acspl_test::contains(done.output, "DONE"),
            "completed run should print DONE: " + done.output);
        // 达到 --max-ticks 上限返回 3。
        acspl_test::TempDir temp("cli_ticks");
        const auto long_script = temp.path() / "long.pro";
        acspl_test::write_text_file(long_script,
            "INT n\nWHILE n < 100\n    n++\nEND\nSTOP\n");
        const auto limited = acspl_test::call_cli(
            {"run", long_script.u8string(), "--max-ticks", "2"});
        acspl_test::expect(limited.code == 3, "tick limit should exit with 3: " + limited.output);
        acspl_test::expect(acspl_test::contains(limited.output, "tick limit reached"),
            "tick limit message: " + limited.output);
        // 未知选项返回 1。
        const auto bad = acspl_test::call_cli({"run", ACSPL_TEST_SCRIPT, "--not-an-option", "1"});
        acspl_test::expect(bad.code == 1, "unknown option should exit with 1: " + bad.output);
    });
}
