#pragma once

/// FUNdemo1() 不接收输入，args 为 nullptr，返回 10。
extern "C" double acspl_ext_fundemo1(const double* args) noexcept;

/// FUNdemo2(x) 接收一个输入，返回 x 的两倍。
extern "C" double acspl_ext_fundemo2(const double* args) noexcept;

/// FUNdemo3(x, y) 接收两个输入，返回 x - y。
extern "C" double acspl_ext_fundemo3(const double* args) noexcept;
