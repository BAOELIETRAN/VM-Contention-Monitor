#ifndef BW_PROBE_H
#define BW_PROBE_H

#include "utils.h"

/*
    - caller will call bw_probe every 100ms.
    - bw_probe will run for 1ms.
    - no warm-up between calls.
    - NT stores --> no cache pollution.
*/
class bw_probe{
    private:
        struct alignas(g_alignment) node{
            node* next{};
        };
        std::size_t m_buffer_size{};
        std::vector<node> m_buffer{};
        // # of bytes got written per call so that 1 call = ~1ms
        std::size_t m_bytes_per_call{};
        double m_tsc_ticks_per_ns{};
        // store the last position in the buffer
        node* m_cur_node{};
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
        static std::size_t rec_buffer_size();
        double measure_bandwidth();
        std::size_t get_buffer_size(){ return m_buffer_size; }
        std::size_t get_bytes_per_call(){ return m_bytes_per_call; }
        double get_tsc_ticks_per_ns(){ return m_tsc_ticks_per_ns; }
};

#endif