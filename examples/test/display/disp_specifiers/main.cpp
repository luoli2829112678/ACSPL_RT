// 例程：DISP 说明符、宽度与转义（手册 文本输出表）。
// 验证内容：支持 %d、%i、%u、%x、%X、%e、%E、%f、%g、%G、%c、%s、%%、宽度、精度和常用转义。
// 预期结果：所有格式说明符和转义按预期输出，变量字符串中的百分号原样输出。
#include "test_support.hpp"

int main()
{
    // 运行同目录的 program.pro，由 check_program 比较变量和 stdout 片段。
    return acspl_test::check_program(
        ACSPL_TEST_SCRIPT,          // 测试构建系统传入的脚本绝对路径。
        {},                         // 没有需要从宿主读取的变量。
        "DISP 说明符、宽度与转义",
        {"d=42 i=-7 u=42 x=ff X=FF", "e=1.23e+003 E=1.23E+003 f=12.50 g=0.5 G=1E+006", "c=A s=[100% ready] pct=%", "width=[  3.50] zero=[00042]", "tab=[\t] slash=[\\] hex=[A]", "100% ready", "no-newline tail"});   // 期望的 stdout 片段。
}
