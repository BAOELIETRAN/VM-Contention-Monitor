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

constexpr std::size_t g_alignment = 64;
constexpr std::size_t g_cache_line_size = 64;

#endif