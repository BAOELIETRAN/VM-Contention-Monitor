#include "bw_probe.h"

// un-named namespace --> stuff inside is internal linkage
namespace{
    /*
        - with default buffer size:
            - total # of writes ~2,000,000.
            - # of writes per call ~280,000.
        - --> we need to choose a range for each.
    */
    // 1 write = 1 node = 1 cache line = 64 bytes (~0.7ns at ~90 GB/s)
    // calibration burst: min # of writes (64 MB)
    constexpr std::size_t g_min_calib_writes = 1000000;
    // calibration burst: max # of writes (256 MB)
    constexpr std::size_t g_max_calib_writes = 4000000;
    // target len of each call in ns (0.2ms --> ~18 MB at ~90 GB/s)
    constexpr std::size_t g_target_ns_per_call = 200000;
    // limits for # of writes per call (3.2 MB --> 32 MB)
    constexpr std::size_t g_min_writes_per_call = 50000;
    constexpr std::size_t g_max_writes_per_call = 500000;
    // warmup time before the next actual probe call
    constexpr std::size_t g_warmup_time = 2000000;
}

bw_probe::bw_probe(std::size_t buffer_size){
    if (buffer_size < 32*1024*1024 || buffer_size % element_size != 0){
        throw std::invalid_argument("Invalid buffer size");
    }
    m_buffer_size = buffer_size;
    m_num_nodes = buffer_size / element_size;
    m_buffer.resize(m_num_nodes);
    // calibrate the TSC frequency --> use to convert ticks to ns
    unsigned int aux{};
    auto clock_start = std::chrono::steady_clock::now();
    auto tsc_start = tsc_start_helper();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    auto clock_end = std::chrono::steady_clock::now();
    auto tsc_end = tsc_end_helper(&aux);
    m_tsc_ticks_per_ns = static_cast<double>(tsc_end - tsc_start) / std::chrono::duration<double, std::nano>(clock_end - clock_start).count();
    // # of bytes visited per call such that a call on a quiet machine can last ~ 0.2ms
    m_cur_index = 0;
    std::size_t calib_writes{std::clamp(m_num_nodes, g_min_calib_writes, g_max_calib_writes)};
    std::size_t test_num_bytes = calib_writes * element_size;
    // warmup after a 100ms sleep so we can measure with real speed later
    burst_helper(test_num_bytes);
    // measure # of bytes per call
    double cur_bandwidth = burst_helper(test_num_bytes);
    if (cur_bandwidth <= 0 || cur_bandwidth >= 200) throw std::runtime_error("Absurd bandwidth measured");
    std::size_t num_bytes_per_call = cur_bandwidth * g_target_ns_per_call;
    double cur_num_writes_per_call = static_cast<double>(num_bytes_per_call) / element_size;
    double rounded_num_writes_per_call = std::round(cur_num_writes_per_call / 1000.0) * 1000.0;
    std::size_t num_writes_per_call = static_cast<std::size_t>(rounded_num_writes_per_call);
    m_bytes_per_call = std::clamp(num_writes_per_call, g_min_writes_per_call, g_max_writes_per_call) * element_size;
}

double bw_probe::burst_helper(std::size_t num_bytes){
    if (num_bytes == 0 || num_bytes % element_size != 0){
        throw std::invalid_argument("invalid number of bytes");
    }
    std::size_t num_elements = num_bytes / element_size;
    const __m128i simd_vec = _mm_set1_epi32(1);
    node* const buffer = m_buffer.data();
    const std::size_t num_nodes = m_num_nodes;
    std::size_t cur_index = m_cur_index;
    unsigned int aux{};
    auto start_time = tsc_start_helper();
    // do NT write
    for (std::size_t index = 0; index < num_elements; index ++){
        __m128i* start_addr = reinterpret_cast<__m128i*>(buffer + cur_index);
        _mm_stream_si128(start_addr, simd_vec);
        _mm_stream_si128(start_addr + 1, simd_vec);
        _mm_stream_si128(start_addr + 2, simd_vec);
        _mm_stream_si128(start_addr + 3, simd_vec);
        // wrapping check
        cur_index ++;
        if (cur_index == num_nodes) cur_index = 0;
    }
    _mm_sfence();
    auto end_time = tsc_end_helper(&aux);
    m_cur_index = cur_index;
    double elapsed_time = static_cast<double>(end_time - start_time) / m_tsc_ticks_per_ns;
    return static_cast<double>(num_bytes) / elapsed_time;
}

double bw_probe::measure_bandwidth(){
    auto start_time = std::chrono::steady_clock::now();
    while (std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start_time).count() < g_warmup_time){
        burst_helper(m_bytes_per_call);
    }
    double cur_bandwidth = burst_helper(m_bytes_per_call); 
    return cur_bandwidth;
}