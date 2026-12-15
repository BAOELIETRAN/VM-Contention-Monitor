#ifndef BW_PROBE_H
#define BW_PROBE_H

#include "utils.h"
#include <immintrin.h>

/*
    - caller will call bw_probe every 100ms.
    - bw_probe will run for 0.2ms.
    - no warm-up between calls.
    - NT stores --> no cache pollution.
*/
class bw_probe{
    private:
        struct alignas(g_alignment) node{
            std::size_t value{};
        };
        static const std::size_t element_size = 64;
        static const std::size_t default_buffer_size = 134217728;
        std::size_t m_buffer_size{};
        std::size_t m_num_nodes{};
        std::vector<node> m_buffer{};
        // # of bytes got written per call so that 1 call = ~1ms
        std::size_t m_bytes_per_call{};
        double m_tsc_ticks_per_ns{};
        // store the last position in the buffer
        std::size_t m_cur_index{};
        node* m_cur_node{};
        double chase_ns_per_write(std::size_t num_writes);
        /*
            - write num_bytes bytes with NT stores 
              from the current offset.
            - time it.
            - return GB/s.
        */
        double burst_helper(std::size_t num_bytes); 
    public:
        bw_probe() = delete;
        explicit bw_probe(std::size_t buffer_size);
        bw_probe(const bw_probe& other_bw_probe) = delete;
        bw_probe(bw_probe&& other_bw_probe) = delete;
        bw_probe& operator=(const bw_probe& other_bw_probe) = delete;
        bw_probe& operator=(bw_probe&& other_bw_probe) = delete;
        double measure_bandwidth();
        std::size_t get_buffer_size(){ return m_buffer_size; }
        static std::size_t rec_buffer_size(){ return default_buffer_size; }
        std::size_t get_bytes_per_call(){ return m_bytes_per_call; }
        double get_tsc_ticks_per_ns(){ return m_tsc_ticks_per_ns; }
};

#endif