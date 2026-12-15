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
}

// 1 load = 1 node visited
double bw_probe::chase_ns_per_write(std::size_t num_writes){
    unsigned int aux{};
    auto lap_start_time = tsc_start_helper();
    // do NT write
    for (std::size_t index = 0; index < num_writes; index ++){
        __m128i* start_addr = reinterpret_cast<__m128i*>(&m_buffer[index]);
        // each simd vec is 16 bytes with four 1s.
        const __m128i simd_vec = _mm_set1_epi32(1);
        _mm_stream_si128(start_addr, simd_vec);
        _mm_stream_si128(start_addr + 1, simd_vec);
        _mm_stream_si128(start_addr + 2, simd_vec);
        _mm_stream_si128(start_addr + 3, simd_vec);
        // after the write, the struct will have sixteen 1s, with each number 1 is 4 bytes.
        // value field is std::size_t --> 8 bytes in size --> it takes first two 1s.
        // struct is just an array of bytes --> we are adjusting bytes inside struct.
    }
    auto lap_end_time = tsc_end_helper(&aux);
    double lap_time = static_cast<double>(lap_end_time - lap_start_time) / m_tsc_ticks_per_ns;
    double time_per_write = lap_time / num_writes;
    return time_per_write;
}

bw_probe::bw_probe(std::size_t buffer_size){
    if (buffer_size < 4096 || buffer_size % element_size != 0){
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
    m_cur_node = &m_buffer[m_cur_index];
    std::size_t calib_writes{std::clamp(m_num_nodes, g_min_calib_writes, g_max_calib_writes)};
    double cur_time_per_write = chase_ns_per_write(calib_writes);
    if (cur_time_per_write < 0.1) throw std::runtime_error("Invalid time per load");
    double raw_writes = g_target_ns_per_call / cur_time_per_write;
    double rounded_writes = std::round(raw_writes/1000.0) * 1000.0;
    std::size_t writes = static_cast<std::size_t>(rounded_writes);
    // each write is 64 bytes
    m_bytes_per_call = std::clamp(writes, g_min_writes_per_call, g_max_writes_per_call) * element_size;
}

double bw_probe::burst_helper(std::size_t num_bytes){
    if (num_bytes == 0 || num_bytes % element_size != 0){
        throw std::invalid_argument("invalid number of bytes");
    }
    std::size_t num_elements = num_bytes / element_size;
    unsigned int aux{};
    auto start_time = tsc_start_helper();
    // do NT write
    for (std::size_t index = 0; index < num_elements; index ++){
        __m128i* start_addr = reinterpret_cast<__m128i*>(m_cur_node);
        const __m128i simd_vec = _mm_set1_epi32(1);
        _mm_stream_si128(start_addr, simd_vec);
        _mm_stream_si128(start_addr + 1, simd_vec);
        _mm_stream_si128(start_addr + 2, simd_vec);
        _mm_stream_si128(start_addr + 3, simd_vec);
        // wrapping check
        m_cur_index ++;
        m_cur_node = &m_buffer[m_cur_index];
        if (m_cur_index >= m_buffer_size){
            m_cur_index = 0;
            m_cur_node = &m_buffer[m_cur_index];
        }
    }
    auto end_time = tsc_end_helper(&aux);
    double elapsed_time = static_cast<double>(end_time - start_time) / m_tsc_ticks_per_ns;
    return static_cast<double>(num_bytes) / elapsed_time;
}

double bw_probe::measure_bandwidth(){
    double cur_bandwidth = burst_helper(m_bytes_per_call); 
    return cur_bandwidth;
}