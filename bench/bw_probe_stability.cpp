#include "bw_probe.h"
#include <iostream>
#include <string>
#include <string_view>

// keep the core awake during the gap
void busy_wait(std::chrono::nanoseconds gap){
    auto deadline = std::chrono::steady_clock::now() + gap;
    while (std::chrono::steady_clock::now() < deadline){
        _mm_pause();
    }
}

int main(int argc, char* argv[]){
    try{
        if (argc == 2 && std::string_view{argv[1]} == "--header"){
            std::cout << "gap,buffer_size_bytes,call,gb_per_s" << '\n';
            return EXIT_SUCCESS;
        }
        // gap: what the core does in the 100ms between 2 calls
        //  - none : no gap, calls run back to back
        //  - busy : core stays awake
        //  - sleep: core is idle (what the daemon will do)
        std::string_view gap_mode{argc >= 2 ? argv[1] : ""};
        if (argc > 3 || (gap_mode != "none" && gap_mode != "busy" && gap_mode != "sleep")){
            std::cerr << "Usage: ./bw_probe_stability <none|busy|sleep> <optional_buffer_size>" << '\n';
            return EXIT_FAILURE;
        }
        std::size_t buffer_size = bw_probe::rec_buffer_size();
        if (argc == 3) buffer_size = std::stoull(argv[2]);

        bw_probe new_bw_probe{buffer_size};
        std::cerr << "TSC freq (GHz): " << new_bw_probe.get_tsc_ticks_per_ns() << '\n';
        std::cerr << "Bytes per call: " << new_bw_probe.get_bytes_per_call() << '\n';

        constexpr std::chrono::milliseconds gap{100};
        for (std::size_t call = 1; call <= 100; call ++){
            // gap comes first --> call 1 is measured under the same condition as the others
            if (gap_mode == "busy") busy_wait(gap);
            else if (gap_mode == "sleep") std::this_thread::sleep_for(gap);
            // actual run
            double gb_per_s = new_bw_probe.measure_bandwidth();
            std::cout << gap_mode << ',' << buffer_size << ',' << call << ',' << gb_per_s << '\n';
        }
    }
    catch (const std::exception& e){
        std::cerr << "Error: " << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
