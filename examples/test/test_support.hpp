#pragma once
// 例程测试公共支撑头文件。
// 每个例程的 main.cpp 都包含本文件，使用同一套宿主调用、输出捕获和断言工具。
// 本文件只属于 examples/test，根工程 CMakeLists.txt 不引用它；删除整个 test 目录不影响根工程编译。

#include "ACSPL.hpp"
#include "cli.hpp"

#if defined(_WIN32)
#include <io.h>
#else
#include <unistd.h>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace acspl_test {

// 测试失败时抛出的异常，由顶层 guard 统一打印 FAIL 信息。
struct Failure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// 直接报告测试失败。
[[noreturn]] inline void fail(const std::string& message)
{
    throw Failure(message);
}

// 断言条件为真。
inline void expect(bool condition, const std::string& message)
{
    if (!condition) fail(message);
}

// 把 double 格式化成便于比较失败时阅读的文本。
inline std::string number_text(double value)
{
    std::ostringstream stream;
    stream.precision(17);
    stream << value;
    return stream.str();
}

// 断言浮点结果在给定误差内。
inline void expect_value(double actual, double expected, double tolerance, const std::string& what)
{
    if (!std::isfinite(actual) || std::fabs(actual - expected) > tolerance)
        fail(what + ": expected " + number_text(expected) + " but got " + number_text(actual));
}

// 每个例程期望的变量值；tolerance 默认 1e-12。
struct VariableCheck {
    std::string name;
    double expected;
    double tolerance = 1e-12;
};

// 可编程仿真时钟，用于 WAIT、TILL 超时、TIME 和项目周期测试。
// 每个测试进程只运行一个例程，因此全局静态状态不会相互干扰。
namespace SimClock {
inline std::uint64_t& state()
{
    static std::uint64_t value = 0;
    return value;
}

// ACSPL 时钟回调，返回当前纳秒数。
inline std::uint64_t read() noexcept
{
    return state();
}

// 重置仿真时钟。
inline void reset(std::uint64_t nanoseconds = 0) noexcept
{
    state() = nanoseconds;
}

// 推进纳秒。
inline void advance_ns(std::uint64_t nanoseconds) noexcept
{
    state() += nanoseconds;
}

// 推进毫秒。
inline void advance_ms(double milliseconds) noexcept
{
    state() += static_cast<std::uint64_t>(milliseconds * 1000000.0 + 0.5);
}
} // namespace SimClock

// 获取 stdio 文件描述符，屏蔽 Windows 与 POSIX 的名称差异。
inline int fd_of(std::FILE* stream)
{
#if defined(_WIN32)
    return _fileno(stream);
#else
    return fileno(stream);
#endif
}

// 复制文件描述符。
inline int duplicate_fd(int fd)
{
#if defined(_WIN32)
    return _dup(fd);
#else
    return dup(fd);
#endif
}

// 把文件描述符复制到另一个描述符。
inline int redirect_fd(int from, int to)
{
#if defined(_WIN32)
    return _dup2(from, to);
#else
    return dup2(from, to);
#endif
}

// 关闭文件描述符。
inline void close_fd(int fd)
{
#if defined(_WIN32)
    _close(fd);
#else
    close(fd);
#endif
}

// 捕获一次调用期间写入 stdout 和 stderr 的内容，并可提供临时 stdin。
// 析构时恢复原描述符，因此测试失败也不会留下被重定向的标准流。
class Capture {
public:
    explicit Capture(std::string_view input = {})
    {
        // 先刷新已有缓冲，避免旧内容进入捕获文件。
        std::cout.flush();
        std::cerr.flush();
        std::fflush(stdout);
        std::fflush(stderr);

        out_file_ = std::tmpfile();
        err_file_ = std::tmpfile();
        if (!out_file_ || !err_file_) fail("cannot create temporary capture files");

        saved_out_ = duplicate_fd(fd_of(stdout));
        saved_err_ = duplicate_fd(fd_of(stderr));
        if (saved_out_ < 0 || saved_err_ < 0)
            fail("cannot duplicate standard output descriptors");
        if (redirect_fd(fd_of(out_file_), fd_of(stdout)) != 0
            || redirect_fd(fd_of(err_file_), fd_of(stderr)) != 0)
            fail("cannot redirect standard output descriptors");

        // 仅当需要给 CLI 调试器等交互入口提供输入时才重定向 stdin。
        if (!input.empty()) {
            in_file_ = std::tmpfile();
            if (!in_file_) fail("cannot create temporary input file");
            if (std::fwrite(input.data(), 1, input.size(), in_file_) != input.size()
                || std::fflush(in_file_) != 0 || std::fseek(in_file_, 0, SEEK_SET) != 0)
                fail("cannot prepare temporary input");
            saved_in_ = duplicate_fd(fd_of(stdin));
            if (saved_in_ < 0 || redirect_fd(fd_of(in_file_), fd_of(stdin)) != 0)
                fail("cannot redirect standard input");
            std::cin.clear();
        }
    }

    Capture(const Capture&) = delete;
    Capture& operator=(const Capture&) = delete;

    // 结束捕获，恢复标准流并返回 stdout 与 stderr 的合并内容。
    std::string finish()
    {
        if (!out_file_ && !err_file_) return {};
        std::cout.flush();
        std::cerr.flush();
        std::fflush(stdout);
        std::fflush(stderr);

        if (saved_out_ >= 0) {
            (void)redirect_fd(saved_out_, fd_of(stdout));
            close_fd(saved_out_);
            saved_out_ = -1;
        }
        if (saved_err_ >= 0) {
            (void)redirect_fd(saved_err_, fd_of(stderr));
            close_fd(saved_err_);
            saved_err_ = -1;
        }
        if (saved_in_ >= 0) {
            (void)redirect_fd(saved_in_, fd_of(stdin));
            close_fd(saved_in_);
            saved_in_ = -1;
            std::cin.clear();
        }

        std::string text = read_file(out_file_);
        text += read_file(err_file_);
        std::fclose(out_file_);
        std::fclose(err_file_);
        out_file_ = nullptr;
        err_file_ = nullptr;
        if (in_file_) {
            std::fclose(in_file_);
            in_file_ = nullptr;
        }
        return text;
    }

    ~Capture()
    {
        if (out_file_ || err_file_) {
            try {
                (void)finish();
            } catch (...) {
                // 析构期间不覆盖原有异常。
            }
        }
    }

private:
    static std::string read_file(std::FILE* file)
    {
        if (!file) return {};
        std::fflush(file);
        std::fseek(file, 0, SEEK_END);
        const long size = std::ftell(file);
        std::fseek(file, 0, SEEK_SET);
        if (size <= 0) return {};
        std::string text(static_cast<std::size_t>(size), '\0');
        const auto count = std::fread(text.data(), 1, text.size(), file);
        text.resize(count);
        return text;
    }

    std::FILE* out_file_ = nullptr;
    std::FILE* err_file_ = nullptr;
    std::FILE* in_file_ = nullptr;
    int saved_out_ = -1;
    int saved_err_ = -1;
    int saved_in_ = -1;
};

// 创建唯一临时目录；析构时递归删除，避免测试留下文件。
class TempDir {
public:
    explicit TempDir(const std::string& tag)
    {
        const auto unique = static_cast<unsigned long long>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count());
        path_ = std::filesystem::temp_directory_path()
            / ("acspl_test_" + tag + "_" + std::to_string(unique));
        std::error_code error;
        std::filesystem::create_directories(path_, error);
        if (error) fail("cannot create temporary directory: " + error.message());
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    ~TempDir()
    {
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }

    const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

// 以二进制方式写出 UTF-8 文本文件。
inline void write_text_file(const std::filesystem::path& path, std::string_view text)
{
    std::ofstream output(path, std::ios::binary);
    output.write(text.data(), static_cast<std::streamsize>(text.size()));
    output.close();
    if (!output) fail("cannot write file: " + path.u8string());
}

// 读取文本文件。
inline std::string read_text_file(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) fail("cannot read file: " + path.u8string());
    std::ostringstream contents;
    contents << input.rdbuf();
    return contents.str();
}

// 检查文本是否包含指定子串。
inline bool contains(std::string_view text, std::string_view needle)
{
    return text.find(needle) != std::string_view::npos;
}

// 把多行文本压缩成单行，便于在测试报告和日志中核对实际输出。
inline std::string one_line(std::string_view text)
{
    std::string result;
    result.reserve(text.size());
    for (const char ch : text) {
        if (ch == '\n') result += "\\n";
        else if (ch == '\r') result += "\\r";
        else if (ch == '\t') result += "\\t";
        else result += ch;
    }
    return result;
}

// 运行单 Buffer 程序直到 STOP，期间出现故障立即失败。
inline void run_until_stop(ACSPL& controller, ACSPL::BufferId id, std::size_t max_cycles,
                           const std::function<void(unsigned, ACSPL&)>& before_tick = {})
{
    for (std::size_t cycle = 0; cycle < max_cycles; ++cycle) {
        if (before_tick) before_tick(static_cast<unsigned>(cycle), controller);
        const auto& statuses = controller.RT();
        const auto fault = controller.HRAPL_GetFault(id);
        if (!fault.empty()) fail("unexpected fault: " + fault);
        if (statuses.at(id) == ACSPL::Status::compiled) return;
    }
    fail("program did not reach STOP within " + std::to_string(max_cycles) + " cycles");
}

// 读取一个数值变量并校验。
inline double check_variable(const ACSPL& controller, ACSPL::BufferId id, const VariableCheck& check)
{
    double value = 0;
    try {
        value = controller.HRAPL_GetVariableValue(id, check.name);
    } catch (const std::exception& error) {
        fail("cannot read variable " + check.name + ": " + error.what());
    }
    expect_value(value, check.expected, check.tolerance, "variable " + check.name);
    return value;
}

// 运行给定脚本并检查变量与 stdout 片段。
// 程序输出被捕获；失败信息会附上脚本实际输出，便于定位。
inline int check_program(const char* script, std::initializer_list<VariableCheck> expected,
                         const char* title, std::initializer_list<std::string> output_substrings = {})
{
    try {
        Capture capture;
        std::string output;
        std::string variables_text;
        try {
            ACSPL controller;
            // 使用确定性的仿真时钟：每个 RT 周期先推进 1 ms，
            // 使 WAIT 与 TILL 超时测试不依赖真实时间。
            SimClock::reset();
            controller.HRAPL_Initialize(128, SimClock::read);
            controller.HRAPL_AddBuffer(0, script);
            controller.HRAPL_CompileProject();
            if (const auto fault = controller.HRAPL_GetFault(0); !fault.empty())
                fail("compile fault: " + fault);
            controller.HRAPL_StartBuffer(0);
            run_until_stop(controller, 0, 1000, [](unsigned, ACSPL&) { SimClock::advance_ms(1); });
            for (const auto& check : expected) {
                const double actual = check_variable(controller, 0, check);
                if (!variables_text.empty()) variables_text += ", ";
                variables_text += check.name + "=" + number_text(actual);
            }
        } catch (const std::exception& error) {
            output = capture.finish();
            fail(std::string(error.what()) + "\n--- program output ---\n" + output);
        }
        output = capture.finish();
        for (const auto& expected_text : output_substrings) {
            if (!contains(output, expected_text))
                fail("program output does not contain [" + expected_text + "]\n--- program output ---\n" + output);
        }
        std::cout << "PASS: " << title << '\n';
        if (!variables_text.empty()) std::cout << "INFO variables: " << variables_text << '\n';
        std::cout << "INFO stdout: " << one_line(output) << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << title << ": " << error.what() << '\n';
        return 1;
    }
}

// 执行自定义测试体并统一处理 PASS/FAIL 输出。
inline int run_case(const char* title, const std::function<void()>& body)
{
    try {
        body();
        std::cout << "PASS: " << title << '\n';
        std::cout << "INFO custom: all assertions passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << title << ": " << error.what() << '\n';
        return 1;
    }
}

// 断言调用抛出指定类型的异常；Exception 默认接受任意 std::exception 派生异常。
template <typename Exception = std::exception>
inline void expect_throws(const std::function<void()>& body, const std::string& what)
{
    try {
        body();
    } catch (const Exception&) {
        return;
    } catch (...) {
        fail(what + ": threw an unexpected exception type");
    }
    fail(what + ": expected an exception but none was thrown");
}

// 断言调用抛出异常且异常文本包含指定片段。
inline void expect_throws_containing(const std::function<void()>& body, std::string_view needle,
                                     const std::string& what)
{
    try {
        body();
    } catch (const std::exception& error) {
        if (!contains(error.what(), needle))
            fail(what + ": exception text [" + error.what() + "] does not contain [" + std::string(needle) + "]");
        return;
    } catch (...) {
        fail(what + ": threw a non-standard exception");
    }
    fail(what + ": expected an exception but none was thrown");
}

// 运行期望失败的脚本。阶段限定编译期或运行期；message 为空表示只核对行号。
enum class FaultStage { either, compile, runtime };
struct FaultOptions {
    FaultStage stage = FaultStage::either;
    std::size_t max_line_tokens = 128;
    std::size_t max_cycles = 1000;
    ACSPL::Clock clock = nullptr;
};

// 检查故障文本是否包含行号和指定原因。
inline bool fault_matches(const std::string& fault, std::size_t line, std::string_view message)
{
    if (line != 0 && !contains(fault, "line " + std::to_string(line) + ":")) return false;
    if (!message.empty() && !contains(fault, message)) return false;
    return true;
}

inline int check_fault(const char* script, std::size_t line, std::string_view message, const char* title,
                       FaultOptions options = {})
{
    try {
        ACSPL controller;
        controller.HRAPL_Initialize(options.max_line_tokens, options.clock);
        controller.HRAPL_AddBuffer(0, script);
        controller.HRAPL_CompileProject();
        auto fault = controller.HRAPL_GetFault(0);
        if (!fault.empty()) {
            if (options.stage == FaultStage::runtime)
                fail("expected a runtime fault but compilation failed: " + fault);
            if (!fault_matches(fault, line, message))
                fail("compile fault does not match expected line [" + std::to_string(line)
                     + "] or reason [" + std::string(message) + "]: " + fault);
            std::cout << "PASS: " << title << '\n';
            std::cout << "INFO fault: " << one_line(fault) << '\n';
            return 0;
        }
        if (options.stage == FaultStage::compile)
            fail("expected a compile fault but compilation succeeded");
        controller.HRAPL_StartBuffer(0);
        for (std::size_t cycle = 0; cycle < options.max_cycles; ++cycle) {
            controller.RT();
            fault = controller.HRAPL_GetFault(0);
            if (!fault.empty()) {
                if (!fault_matches(fault, line, message))
                    fail("runtime fault does not match expected line [" + std::to_string(line)
                         + "] or reason [" + std::string(message) + "]: " + fault);
                if (controller.HRAPL_GetStatus(0) != ACSPL::Status::compiled)
                    fail("faulted buffer should stop and report compiled status");
                std::cout << "PASS: " << title << '\n';
                std::cout << "INFO fault: " << one_line(fault) << '\n';
                return 0;
            }
            if (controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled)
                fail("program stopped without the expected fault");
        }
        fail("program did not fault within " + std::to_string(options.max_cycles) + " cycles");
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << title << ": " << error.what() << '\n';
        return 1;
    }
}

// 使用临时 D-Buffer 运行脚本并检查编译期故障。
inline int check_fault_with_dbuffer(const char* script, std::string_view dbuffer_source,
                                    std::size_t line, std::string_view message, const char* title)
{
    try {
        TempDir temp("dbuffer_fault");
        const auto dbuf = temp.path() / "test.dbuf";
        write_text_file(dbuf, dbuffer_source);
        ACSPL controller;
        controller.HRAPL_Initialize();
        controller.HRAPL_AddDBuffer(dbuf.u8string());
        controller.HRAPL_AddBuffer(0, script);
        controller.HRAPL_CompileProject();
        const auto fault = controller.HRAPL_GetFault(0);
        if (fault.empty()) fail("expected a compile fault but compilation succeeded");
        if (!fault_matches(fault, line, message))
            fail("compile fault does not match expected line [" + std::to_string(line)
                 + "] or reason [" + std::string(message) + "]: " + fault);
        std::cout << "PASS: " << title << '\n';
        std::cout << "INFO fault: " << one_line(fault) << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << title << ": " << error.what() << '\n';
        return 1;
    }
}

// 在进程内调用 CLI，返回退出码和合并后的 stdout/stderr。
struct CliResult {
    int code = 0;
    std::string output;
};

inline CliResult call_cli(const std::vector<std::string>& args, const std::string& input = {})
{
    // CLI 把 argv[0] 当作程序名，这里补一个固定名称。
    std::vector<std::string> storage;
    storage.reserve(args.size() + 1);
    storage.emplace_back("HRAPL_Test");
    storage.insert(storage.end(), args.begin(), args.end());
    std::vector<char*> argv;
    argv.reserve(storage.size());
    for (auto& arg : storage) argv.push_back(arg.data());
    Capture capture(input);
    const int code = HRAPL_RunACSPLCLI(static_cast<int>(argv.size()), argv.data());
    return {code, capture.finish()};
}

// 校验 CLI 退出码与输出片段。
inline int check_cli(const char* title, const std::vector<std::string>& args, int expected_code,
                     std::initializer_list<std::string> output_substrings = {},
                     const std::string& input = {})
{
    try {
        const auto result = call_cli(args, input);
        if (result.code != expected_code)
            fail("CLI exit code expected " + std::to_string(expected_code) + " but got "
                 + std::to_string(result.code) + "\n--- CLI output ---\n" + result.output);
        for (const auto& expected : output_substrings) {
            if (!contains(result.output, expected))
                fail("CLI output does not contain [" + expected + "]\n--- CLI output ---\n" + result.output);
        }
        std::cout << "PASS: " << title << '\n';
        std::cout << "INFO exit: " << result.code << '\n';
        std::cout << "INFO cli_output: " << one_line(result.output) << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << title << ": " << error.what() << '\n';
        return 1;
    }
}

// ---------------------------------------------------------------------------
// 原生 C 接口测试支撑。
// 测试程序先调用 CLI 生成 acspl.cpp/acspl.h，再用测试构建时的 C++ 编译器
// 编译生成的实现和测试驱动，最后运行驱动并检查输出。
// ---------------------------------------------------------------------------

#if !defined(ACSPL_TEST_CXX) || !defined(ACSPL_TEST_REPO_ROOT)
#define ACSPL_TEST_CXX "g++"
#define ACSPL_TEST_REPO_ROOT "."
#endif

#if defined(_WIN32)
inline constexpr const char* executable_suffix = ".exe";
#else
inline constexpr const char* executable_suffix = "";
#endif

// 给命令行参数加双引号。
inline std::string shell_quote(const std::filesystem::path& value)
{
    // 使用通用分隔符，避免 Windows 反斜杠和转义字符混淆命令行解析。
    return "\"" + value.generic_u8string() + "\"";
}

// 运行命令并把 stdout/stderr 写入日志文件；返回命令退出码。
inline int run_command(const std::string& command, const std::filesystem::path& log, std::string& output)
{
#if defined(_WIN32)
    // std::system 会把命令交给 cmd /c。当命令以引号开头且还有其他引号时，
    // cmd 会去掉首尾引号，因此 Windows 上再包一层引号保护重定向路径。
    const std::string full = "\"" + command + " > " + shell_quote(log) + " 2>&1\"";
#else
    const std::string full = command + " > " + shell_quote(log) + " 2>&1";
#endif
    const int code = std::system(full.c_str());
    output.clear();
    if (std::filesystem::exists(log)) output = read_text_file(log);
    return code;
}

// 生成原生代码、编译测试驱动并运行；检查退出码是否为 0 以及输出片段。
inline int check_native(const char* script, const std::string& driver_source,
                        std::initializer_list<std::string> output_substrings, const char* title)
{
    try {
        TempDir temp("native");
        const auto generated = temp.path() / "generated";
        const auto generation = call_cli({"compile", script, generated.u8string()});
        if (generation.code != 0 || !std::filesystem::exists(generated / "acspl.cpp")
            || !std::filesystem::exists(generated / "acspl.h"))
            fail("native code generation failed\n--- CLI output ---\n" + generation.output);

        const auto driver = temp.path() / "driver.cpp";
        write_text_file(driver, driver_source);
        const auto driver_exe = temp.path() / ("driver" + std::string(executable_suffix));
        const auto repo = std::filesystem::u8path(ACSPL_TEST_REPO_ROOT);
        const std::filesystem::path compiler = std::filesystem::u8path(ACSPL_TEST_CXX);

        std::string command = shell_quote(compiler)
            + " -std=c++17 -O0 -fno-fast-math -ffp-contract=off"
            + " -I" + shell_quote(generated)
            + " -I" + shell_quote(repo / "functions")
            + " -I" + shell_quote(repo / "include")
            + " " + shell_quote(driver)
            + " " + shell_quote(generated / "acspl.cpp")
            + " " + shell_quote(repo / "functions" / "host_functions.cpp")
            + " " + shell_quote(repo / "functions" / "system_variables.cpp")
            + " -o " + shell_quote(driver_exe);
        std::string log;
        int code = run_command(command, temp.path() / "compile.log", log);
        if (code != 0)
            fail("native driver compile failed (code " + std::to_string(code) + "):\n"
                 + command + "\n--- compiler output ---\n" + log);

        const auto output_file = temp.path() / "driver.out";
        code = run_command(shell_quote(driver_exe), output_file, log);
        if (code != 0)
            fail("native driver failed (code " + std::to_string(code) + "):\n" + log);
        for (const auto& expected : output_substrings) {
            if (!contains(log, expected))
                fail("native driver output does not contain [" + expected + "]\n--- output ---\n" + log);
        }
        std::cout << "PASS: " << title << '\n';
        std::cout << "INFO native_output: " << one_line(log) << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << title << ": " << error.what() << '\n';
        return 1;
    }
}

} // namespace acspl_test
