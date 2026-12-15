#ifndef UTILS_H
#define UTILS_H

#include <iostream>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>
#include <stdexcept>
#include <random>
#include <format>
#include <chrono>
#include <x86intrin.h>
#include <thread>
#include <cctype>
#include <algorithm>
#include <cmath>

namespace fs = std::filesystem;

inline constexpr std::size_t g_alignment = 64;
inline constexpr std::size_t g_cache_line_size = 64;

/*
    @brief: tsc helpers
*/
std::uint64_t tsc_start_helper();
std::uint64_t tsc_end_helper(unsigned int* aux);

#endif