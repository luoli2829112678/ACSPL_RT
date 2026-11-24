#include "ACSPLHostFunctions.hpp"

#include <limits>

extern "C" double acspl_ext_fundemo1(const double* args) noexcept {
    return args == nullptr ? 10.0 : std::numeric_limits<double>::quiet_NaN();
}

extern "C" double acspl_ext_fundemo2(const double* args) noexcept {
    return args[0] * 2.0;
}

extern "C" double acspl_ext_fundemo3(const double* args) noexcept {
    return args[0] - args[1];
}
