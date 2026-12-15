#include "utils.h"

std::uint64_t tsc_start_helper(){
    _mm_lfence();
    std::uint64_t ticks = __rdtsc();
    _mm_lfence();
    return ticks;
}

std::uint64_t tsc_end_helper(unsigned int* aux){
    std::uint64_t ticks = __rdtscp(aux);
    _mm_lfence();
    return ticks;
}