#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string_view>

namespace acspl_display {

inline constexpr int format_limit = 1024;
inline constexpr std::size_t number_capacity = format_limit + 320;

struct Format {
    char type = 0;
    unsigned width = 0;
    int precision = -1;
    bool zero_pad = false;
};

class Output {
public:
    Output(char* buffer, std::size_t capacity) : bytes_(buffer), capacity_(capacity) {}

    bool HRAPL_Append(std::string_view value) {
        if (value.size() > capacity_ - size_) return false;
        if (!value.empty()) std::copy_n(value.data(), value.size(), bytes_ + size_);
        size_ += value.size();
        return true;
    }

    bool HRAPL_Append(std::string_view value, Format format) {
        if (format.precision >= 0) value = value.substr(0, static_cast<std::size_t>(format.precision));
        return HRAPL_Pad(' ', HRAPL_Shortage(format.width, value.size())) && HRAPL_Append(value);
    }

    bool HRAPL_Append(double value, Format format) {
        if (!std::isfinite(value)) return false;
        if (format.type == 'c') {
            const auto integer = std::round(value);
            if (integer < 0 || integer > 127) return false;
            const char character = static_cast<char>(integer);
            return HRAPL_Pad(' ', HRAPL_Shortage(format.width, 1)) && HRAPL_Append(std::string_view(&character, 1));
        }

        char text[number_capacity];
        const auto end = text + sizeof(text);
        auto length = std::size_t{0};
        std::size_t extra_digits = 0;
        if (format.type == 'd' || format.type == 'i' || format.type == 'u'
            || format.type == 'x' || format.type == 'X') {
            const auto integer = std::round(value);
            const bool signed_decimal = format.type == 'd' || format.type == 'i';
            if (integer < -2147483648.0 || integer > (signed_decimal ? 2147483647.0 : 4294967295.0))
                return false;
            std::to_chars_result rendered;
            if (signed_decimal) {
                rendered = std::to_chars(text, end, static_cast<std::int32_t>(integer));
            } else {
                const auto word = integer < 0 ? static_cast<std::uint32_t>(static_cast<std::int32_t>(integer))
                                              : static_cast<std::uint32_t>(integer);
                rendered = std::to_chars(text, end, word, format.type == 'u' ? 10 : 16);
            }
            if (rendered.ec != std::errc{}) return false;
            length = static_cast<std::size_t>(rendered.ptr - text);
            if (format.type == 'X')
                for (auto* ch = text; ch != rendered.ptr; ++ch)
                    if (*ch >= 'a' && *ch <= 'f') *ch = static_cast<char>(*ch - 'a' + 'A');
            if (format.precision >= 0) {
                if (format.precision == 0 && integer == 0) length = 0;
                extra_digits = HRAPL_Shortage(static_cast<std::size_t>(format.precision),
                                        length - (integer < 0 && signed_decimal ? 1 : 0));
                format.zero_pad = false;
            }
        } else {
            const auto style = format.type == 'f' ? std::chars_format::fixed
                             : format.type == 'e' || format.type == 'E' ? std::chars_format::scientific
                             : std::chars_format::general;
            const auto precision = format.precision < 0 ? 6
                : style == std::chars_format::general && format.precision == 0 ? 1 : format.precision;
            const auto rendered = std::to_chars(text, end, value, style, precision);
            if (rendered.ec != std::errc{}) return false;
            length = static_cast<std::size_t>(rendered.ptr - text);
            auto* exponent = std::find(text, rendered.ptr, 'e');
            if (exponent != rendered.ptr) {
                if (format.type == 'E' || format.type == 'G') *exponent = 'E';
                if (rendered.ptr - exponent == 4) {
                    if (rendered.ptr == end) return false;
                    std::move_backward(exponent + 2, rendered.ptr, rendered.ptr + 1);
                    exponent[2] = '0';
                    ++length;
                }
            }
        }

        auto number = std::string_view(text, length);
        const auto padding = HRAPL_Shortage(format.width, length + extra_digits);
        if (format.zero_pad) extra_digits += padding;
        else if (!HRAPL_Pad(' ', padding)) return false;
        if (extra_digits && !number.empty() && number.front() == '-') {
            if (!HRAPL_Append("-")) return false;
            number.remove_prefix(1);
        }
        return HRAPL_Pad('0', extra_digits) && HRAPL_Append(number);
    }

    bool HRAPL_Publish(bool newline) {
        if (newline && !HRAPL_Append("\n")) return false;
        return std::fwrite(bytes_, 1, size_, stdout) == size_ && std::fflush(stdout) == 0;
    }

private:
    static std::size_t HRAPL_Shortage(std::size_t width, std::size_t length) {
        return width > length ? width - length : 0;
    }

    bool HRAPL_Pad(char value, std::size_t count) {
        if (count > capacity_ - size_) return false;
        std::fill_n(bytes_ + size_, count, value);
        size_ += count;
        return true;
    }

    char* bytes_;
    std::size_t capacity_;
    std::size_t size_ = 0;
};

} // namespace acspl_display
