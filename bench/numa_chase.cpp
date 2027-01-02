#include "utils.h"

template <typename T>
struct alignas(g_alignment) cache_line_node{
    T value{};
    cache_line_node* next{};
};

template <typename T>
std::vector<cache_line_node<T>> build_chain(std::size_t buffer_size){
    std::size_t buffer_len = buffer_size / g_cache_line_size;
    std::vector<cache_line_node<T>> chain(buffer_len, cache_line_node<T>());
    std::vector<std::size_t> index_list{};
    for (std::size_t index = 0; index < buffer_len; index ++){
        index_list.push_back(index);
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
        chain[cur_index].next = &chain[next_index];
    }
    return chain;
}

template <typename T>
std::uint32_t count_steps_in_chain(const std::vector<cache_line_node<T>>& chain){
    std::uint32_t num_steps{};
    const cache_line_node<T>* cur_temp = &chain[0];
    while (num_steps < chain.size()){
        const cache_line_node<T>* next_node = cur_temp->next;
        num_steps ++;
        cur_temp = next_node;
        if (cur_temp == &chain[0]) break;
    }
    return num_steps;
}

template <typename T>
double chase_chain(const std::vector<cache_line_node<T>>& chain, std::uint32_t num_moves){
    std::size_t chain_size = chain.size();
    std::uint32_t num_steps = count_steps_in_chain(chain);
    if (num_steps != static_cast<std::uint32_t>(chain_size)){
        throw std::logic_error("chain is not a single cycle: " + std::to_string(num_steps)
                       + " steps, expected " + std::to_string(chain_size));
    }
    auto start_time = std::chrono::steady_clock::now();
    const cache_line_node<T>* cur_temp = &chain[0];
    for (std::uint32_t move = 0; move < num_moves; move ++){
        const cache_line_node<T>* next_node = cur_temp->next;
        cur_temp = next_node;
    }
    auto end_time = std::chrono::steady_clock::now();
    if (cur_temp != &chain[0]){
        throw std::logic_error("Lap is not finished");
    }
    double elapsed_double = std::chrono::duration<double, std::nano>(end_time - start_time).count();
    double avg_time_per_move = elapsed_double / static_cast<double>(num_moves);
    return avg_time_per_move;
}

/*
    @brief: run this program in a CPU chip, but accessing data in local memory vs distant memory.
*/
int main(int argc, char* argv[]){
    try{
        std::vector<std::size_t> buffer_size_list{};
        std::size_t base_size = 4096;
        std::size_t sweep = 1;
        std::size_t count = 0;
        while (count <= 16){
            buffer_size_list.push_back(base_size * sweep);
            // double each time
            sweep *= 2;
            count ++;
        }
        if (argc == 2 && std::string_view{argv[1]} == "--header"){
            std::cout << "buffer_size,ns_per_load" << '\n';
            return EXIT_SUCCESS;
        }
        if (argc != 1){
            std::cerr << "Usage: ./numa_chase" << '\n';
            return EXIT_FAILURE;
        }
        for (auto& buffer_size : buffer_size_list){
            std::vector<cache_line_node<std::uint32_t>> chain{build_chain<std::uint32_t>(buffer_size)};
            std::size_t cur_sweep_size{buffer_size / g_cache_line_size};
            std::size_t num_moves{cur_sweep_size * (16000000 / cur_sweep_size)};
            double time_per_move = chase_chain(chain, static_cast<std::uint32_t>(num_moves));
            std::cout << buffer_size << ',' << time_per_move << '\n';
        }
    }
    catch (const std::exception& e){
        std::cerr << "Error: " << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}