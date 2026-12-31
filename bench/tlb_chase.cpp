#include "utils.h"

namespace{
    // calib test length -- min # of nodes to test
    constexpr std::size_t g_min_calib_loads = 100000;
    // max # of nodes to test
    constexpr std::size_t g_max_calib_loads = 4000000;
    // target len of each call (1 round of chase) in ns - 50ms
    constexpr std::size_t g_target_ns_per_call = 50000000;
    constexpr std::size_t g_min_loads_per_call = 1000;
    constexpr std::size_t g_max_loads_per_call = 100000000;
}

struct alignas(g_alignment) cache_line_node{
    cache_line_node* next{};
};

std::size_t count_step_in_chain(cache_line_node* buffer, std::size_t buffer_len){
    std::size_t num_steps{};
    const cache_line_node* cur_temp = &buffer[0];
    while (num_steps < buffer_len){
        const cache_line_node* next_node = cur_temp->next;
        num_steps ++;
        cur_temp = next_node;
        if (cur_temp == &buffer[0]) break;
    }
    return num_steps;
}

void build_chain(cache_line_node* buffer, std::size_t buffer_len){
    std::vector<std::size_t> index_list(buffer_len, 0);
    for (std::size_t index = 0; index < buffer_len; index ++){
        index_list[index] = index;
    }
    // pick a seed
    std::uint64_t seed{std::random_device{}()};
    // create a generator
    std::mt19937_64 generator{seed};
    // shuffle the index list
    std::shuffle(index_list.begin(), index_list.end(), generator);
    for (std::size_t index = 0; index < buffer_len; index ++){
        std::size_t cur_index = index_list[index];
        std::size_t next_index = index_list[(index + 1) % buffer_len];
        buffer[cur_index].next = &buffer[next_index];
    }
    // warmup lap
    std::size_t num_steps = count_step_in_chain(buffer, buffer_len);
    if (num_steps != buffer_len){
        throw std::logic_error("chain is not a single cycle: " + std::to_string(num_steps)
                + " steps, expected " + std::to_string(buffer_len));
    }
}

double get_num_tsc_ticks_per_ns(){
    // how many TSC ticks per ns
    unsigned int aux{};
    auto clock_start = std::chrono::steady_clock::now();
    auto tsc_start = tsc_start_helper();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    auto clock_end = std::chrono::steady_clock::now();
    auto tsc_end = tsc_end_helper(&aux);
    double num_tsc_ticks_per_ns = static_cast<double>(tsc_end - tsc_start) / std::chrono::duration<double, std::nano>(clock_end - clock_start).count();
    return num_tsc_ticks_per_ns;    
}

double chase_ns_per_load(cache_line_node*& cur_node, std::size_t num_loads, double num_tsc_ticks_per_ns){
    unsigned int aux{};
    auto lap_start_time = tsc_start_helper();
    std::size_t counter{};
    while (counter < num_loads){
        cache_line_node* next_node = cur_node->next;
        cur_node = next_node;
        counter ++;
    }
    auto lap_end_time = tsc_end_helper(&aux);
    double lap_time = static_cast<double>(lap_end_time - lap_start_time) / num_tsc_ticks_per_ns;
    double time_per_load = lap_time / num_loads;
    return time_per_load;
}

std::size_t get_num_loads(cache_line_node*& cur_node, std::size_t buffer_len, double num_tsc_ticks_per_ns){
    std::size_t calib_loads{std::clamp(buffer_len, g_min_calib_loads, g_max_calib_loads)};
    double cur_time_per_load = chase_ns_per_load(cur_node, calib_loads, num_tsc_ticks_per_ns);
    // cur_time_per_load can not be too small
    if (cur_time_per_load < 0.1){
        throw std::runtime_error("Invalid time per load");
    }
    double raw_loads = g_target_ns_per_call / cur_time_per_load;
    double rounded_loads = std::round(raw_loads / 1000.0) * 1000.0;
    std::size_t loads = static_cast<std::size_t>(rounded_loads);
    std::size_t loads_per_call = std::clamp(loads, g_min_loads_per_call, g_max_loads_per_call);
    return loads_per_call;
}

int main(int argc, char* argv[]){
    try{
        std::vector<std::size_t> buffer_size_list{};
        std::size_t base_size = 16 * 1024;              // 16kB
        std::size_t sweep = 1;
        std::size_t count = 0;
        while (count <= 16){
            buffer_size_list.push_back(base_size * sweep);
            // double each time
            sweep *= 2;
            count ++;
        }
        if (argc == 2 && std::string_view{argv[1]} == "--header"){
            std::cout << "page_mode,array_size_bytes,ns_per_step" << '\n';
            return EXIT_SUCCESS;
        }
        if (argc != 2 && argc != 3){
            std::cerr << "Usage: ./tlb_chase <page_mode: small/huge> <optional_size_bytes: run only this size>" << '\n';
            return EXIT_FAILURE;
        }
        // only one size (used by perf stat in the run script)
        if (argc == 3){
            std::size_t one_size = std::stoull(argv[2]);
            if (one_size < 2 * sizeof(cache_line_node) || one_size % sizeof(cache_line_node) != 0){
                throw std::invalid_argument("size must be a multiple of 64 bytes, at least 128");
            }
            buffer_size_list = {one_size};
        }
        std::string page_mode_str{argv[1]};
        auto cur_page_mode = (page_mode_str == "small")? page_mode::small : page_mode::huge;
        if (page_mode_str != "small" && page_mode_str != "huge"){
            std::cerr << "Usage: page mode is small or huge" << '\n';
            return EXIT_FAILURE;
        }
        double num_tsc_ticks_per_ns = get_num_tsc_ticks_per_ns();
        for (auto& buffer_size : buffer_size_list){
            auto pages_before = count_huge_page_kb();
            void* raw_buffer = alloc_buffer(buffer_size, cur_page_mode);
            auto* buffer = static_cast<cache_line_node*>(raw_buffer);
            cache_line_node* cur_node = &buffer[0];
            std::size_t buffer_len = buffer_size / sizeof(cache_line_node);
            build_chain(buffer, buffer_len);
            // every node is written now --> check we got the page size we asked for
            check_page_mode(pages_before, buffer_size, cur_page_mode);
            std::size_t num_loads = get_num_loads(cur_node, buffer_len, num_tsc_ticks_per_ns);
            perf_counting(true);
            double avg_ns_per_load = chase_ns_per_load(cur_node, num_loads, num_tsc_ticks_per_ns);
            perf_counting(false);
            std::cout << page_mode_str << ',' << buffer_size << ',' << avg_ns_per_load << '\n';
            free_buffer(raw_buffer, buffer_size);
            std::cerr << "address of cur_node: " << cur_node << '\n';
        }
    }
    catch(const std::exception& e){
        std::cerr << "Error: " << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}