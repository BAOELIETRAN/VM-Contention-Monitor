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
#include <unistd.h>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>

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
/*
    @brief: check that a buffer really got the page size we asked for, throw if not
    @param before: count_huge_page_kb() taken BEFORE alloc_buffer
    @note: call it AFTER every page of the buffer was touched (pages only exist once touched)
*/
void check_page_mode(std::pair<std::size_t, std::size_t> before, std::size_t num_bytes, page_mode mode);
/*
    @brief: turn perf stat counting on/off, so perf only counts the timed part
    @note: does nothing unless the run script sets PERF_CTL_FD (see scripts/run_tlb.sh)
*/
void perf_counting(bool on);

#endif