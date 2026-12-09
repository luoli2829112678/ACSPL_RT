#include "ACSPL.hpp"
#include "cli.hpp"

#include <chrono>
#include <exception>
#include <iostream>

#ifdef _WIN32
#include <cstdio>
#include <windows.h>

namespace {
// 示例运行期间按 UTF-8 显示日志，退出时恢复终端原来的代码页。
class HRAPL_ConsoleEncoding {
public:
    HRAPL_ConsoleEncoding() noexcept
    {
        DWORD mode = 0;
        if (!GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode)) return;
        const auto current = GetConsoleOutputCP();
        if (current != 0 && current != CP_UTF8 && SetConsoleOutputCP(CP_UTF8)) {
            previous_ = current;
        }
    }

    ~HRAPL_ConsoleEncoding()
    {
        if (previous_ == 0) return;
        std::fflush(stdout);
        SetConsoleOutputCP(previous_);
    }

private:
    UINT previous_ = 0;
};
} // namespace
#endif

int main(int argc, char** argv)
{
#ifdef _WIN32
    const HRAPL_ConsoleEncoding console_encoding;
#endif

    if (argc > 1) return HRAPL_RunACSPLCLI(argc, argv);

    constexpr ACSPL::BufferId buffer = 0;
        // 单行允许组合 100 条 aaa = aaa + 1; 这样的赋值语句。
        constexpr std::size_t max_line_tokens = 640;
        ACSPL controller;
        controller.HRAPL_Initialize(max_line_tokens);
        controller.HRAPL_AddBuffer(buffer, HRAPL_DEMO_SCRIPT);
        controller.HRAPL_CompileProject();
        if (const auto fault = controller.HRAPL_GetFault(buffer); !fault.empty()) {
            std::cerr << fault << '\n';
            return 1;
        }
        controller.HRAPL_StartBuffer(buffer);

        // 每次 RT 执行一个周期。默认轴控入口只打印请求。
        for (unsigned cycle = 0; cycle < 16; ++cycle) 
        {
            const auto begin = std::chrono::steady_clock::now();
            const auto result = controller.RT(buffer);
            const auto end = std::chrono::steady_clock::now();
            const auto elapsed_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin).count();
            std::cout << "cycle=" << cycle + 1 << " line=" << controller.HRAPL_GetSourceLine(buffer)<< " RTus=" << elapsed_ns/1000.00 << " us" << '\n';
            double aaa = controller.HRAPL_GetVariableValue(0,"aaa");
            std::cout << "aaa=" << aaa << '\n';
            const auto fault = controller.HRAPL_GetFault(buffer);
            if (!fault.empty()) {
                std::cerr << fault << '\n';
                return 1;
            }
            // STOP 后回到已编译、未执行状态。
            if (result.status == ACSPL::Status::compiled) 
            return 0;
        }
        std::cerr << "示例未在预期周期内结束。\n";
    Sleep(1000000);
    return 1;
}
