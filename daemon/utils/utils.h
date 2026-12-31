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
#include <sstream>
#include <limits>
#include <linux/mman.h>
#include <sys/mman.h>

namespace fs = std::filesystem;

enum class page_mode{
    small,              // 4kB
    huge,               // 2MB
};

inline constexpr std::size_t g_alignment = 64;
inline constexpr std::size_t g_cache_line_size = 64;

/*
    @brief: tsc helpers
*/
std::uint64_t tsc_start_helper();
std::uint64_t tsc_end_helper(unsigned int* aux);

/*
    @brief: allocate num_bytes with the chose page size
    @return: pointer
*/
void* alloc_buffer(std::size_t num_bytes, page_mode mode);
/*
    @brief: give the memory back
*/
void free_buffer(void* buffer_ptr, std::size_t num_bytes);
/*
    @brief: check how much of the current program's memory is stored in 2MB pages
*/
std::pair<std::size_t, std::size_t> count_huge_page_kb();

#endif