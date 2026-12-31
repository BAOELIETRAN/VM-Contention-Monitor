#include "utils.h"

// # of accesses per pass (N). At the biggest step (1024 ints = 4 KB), every access is a new page:
//  - 4 KB pages: 8192 pages = 4x the STLB (~2048 entries) --> page walks
//  - 2 MB pages: 8192 x 4 KB = 32 MB = 16 pages --> fits the 32 L1 dTLB slots for 2 MB
constexpr std::size_t num_accesses = 8192;
// keep repeating passes until at least this long, so the timing is not too short
constexpr std::chrono::milliseconds min_measure_time{50};

int main(int argc, char* argv[]){
    try{
        if (argc == 2 && std::string_view{argv[1]} == "--header"){
            std::cout << "page_mode,step_size,increments_per_second" << '\n';
            return EXIT_SUCCESS;
        }
        if (argc != 2 && argc != 3){
            std::cerr << "Usage: ./tlb_stride <page_mode: small/huge> <optional_step: run only this step>" << '\n';
            return EXIT_FAILURE;
        }
        std::string page_mode_str{argv[1]};
        if (page_mode_str != "small" && page_mode_str != "huge"){
            std::cerr << "Usage: page mode is small or huge" << '\n';
            return EXIT_FAILURE;
        }
        auto cur_page_mode = (page_mode_str == "small")? page_mode::small : page_mode::huge;
        // full sweep, or only one step (used by perf stat in the run script)
        std::vector<std::size_t> stride_list{};
        if (argc == 3){
            stride_list.push_back(std::stoull(argv[2]));
            if (stride_list[0] == 0) throw std::invalid_argument("step must be > 0");
        }
        else{
            for (std::size_t stride_size = 1; stride_size <= 1024; stride_size += 8) stride_list.push_back(stride_size);
        }
        for (std::size_t stride_size : stride_list){
            // allocate buffer
            auto pages_before = count_huge_page_kb();
            void* raw_buffer = alloc_buffer(sizeof(std::uint32_t) * num_accesses * stride_size, cur_page_mode);
            auto* buffer = static_cast<std::uint32_t*>(raw_buffer);
            // init the buffer
            for (std::size_t index = 0; index < num_accesses * stride_size; index ++) buffer[index] = 0;
            // every page is touched now --> check we got the page size we asked for
            check_page_mode(pages_before, sizeof(std::uint32_t) * num_accesses * stride_size, cur_page_mode);
            std::size_t total_increments = 0;
            perf_counting(true);
            auto start_time = std::chrono::steady_clock::now();
            auto end_time = start_time;
            // 1 pass = num_accesses increments; check the clock once per pass
            while (end_time - start_time < min_measure_time){
                for (std::size_t index = 0; index < num_accesses * stride_size; index += stride_size){
                    buffer[index] ++;
                }
                total_increments += num_accesses;
                end_time = std::chrono::steady_clock::now();
            }
            perf_counting(false);
            auto elapsed_time = std::chrono::duration<double>(end_time - start_time).count();
            auto increments_per_second = static_cast<double>(total_increments)/elapsed_time;
            // avoid compiler from deleting the loop
            std::size_t check_sum = 0;
            for (std::size_t index = 0; index < num_accesses * stride_size; index ++){
                check_sum += buffer[index];
            }
            std::cerr << "check sum: " << check_sum << '\n';
            std::cout << page_mode_str << ',' << stride_size << ',' << increments_per_second << '\n';
            // free the buffer
            free_buffer(raw_buffer, sizeof(std::uint32_t) * num_accesses * stride_size);
        }
    }
    catch(const std::exception& e){
        std::cerr << "Error: " << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}