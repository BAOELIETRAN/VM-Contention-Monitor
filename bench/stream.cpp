#include <iostream>
#include <fstream>
#include <filesystem>
#include <string>
#include <string_view>
#include <memory>
#include <vector>
#include <format>
#include <stdexcept>
#include <cctype>
#include <cstdlib>
#include <omp.h>

namespace fs = std::filesystem;

std::size_t get_l3_cache_size(){
    fs::path folder_path{"/sys/devices/system/cpu/cpu0/cache/"};
    std::size_t l3_cache_size{};
    bool index_founded{};
    bool size_founded{};
    for (const auto& sub_folder : fs::directory_iterator(folder_path)){
        if (index_founded && size_founded) break;
        if (sub_folder.is_directory()){
            std::string sub_folder_name{sub_folder.path().filename().string()};
            if (sub_folder_name.starts_with("index")){
                // open "level" directly by path (directory listing order is unspecified)
                fs::path level_path{sub_folder.path() / "level"};
                std::ifstream level_stream{level_path};
                // no readable "level" --> not the folder we want, try the next one
                if (!level_stream.is_open()) continue;
                std::string level_line{};
                std::getline(level_stream, level_line);
                if (level_line != "3") continue;
                index_founded = true;
                // this is the L3 folder: its "size" must be readable
                fs::path size_path{sub_folder.path() / "size"};
                std::ifstream file_stream{size_path};
                if (!file_stream.is_open()){
                    throw std::runtime_error(std::format("Can not open file {}", size_path.string()));
                }
                std::string line{};
                std::getline(file_stream, line);
                std::size_t index = 0;
                std::string num_string{};
                std::string suffix{};
                while (index < line.length()){
                    if (std::isdigit(static_cast<unsigned char>(line[index]))){
                        num_string.push_back(line[index]);
                        index ++;
                    }
                    else break;
                }
                while (index < line.length()){
                    suffix.push_back(line[index]);
                    index ++;
                }
                if (num_string.empty() || (!suffix.empty() && suffix != "M" && suffix != "K")){
                    throw std::runtime_error("Invalid cache size");
                }
                std::size_t multiply{};
                if (suffix == "K") multiply = 1024;
                else if (suffix == "M") multiply = 1024 * 1024;
                else if (suffix.empty()) multiply = 1;
                l3_cache_size = static_cast<std::size_t>(std::stoull(num_string) * multiply);
                size_founded = true;
            }
        }
    }
    if (!index_founded || !size_founded){
        throw std::runtime_error("Can not determine L3 cache size");
    }
    return l3_cache_size;
}

int main(int argc, char* argv[]){
    try{
        if (argc == 2 && std::string_view(argv[1]) == "--header"){
            std::cout << "num_threads,kernel,rep,gb_per_s" << '\n';
            return EXIT_SUCCESS;
        }
        if (argc >= 2){
            std::cerr << "Usage: ./stream" << '\n';
            return EXIT_FAILURE;
        }
        const int cur_num_threads = omp_get_max_threads();
        std::cerr << "Number of threads: " << cur_num_threads << '\n';
        std::size_t l3_cache_size = get_l3_cache_size();
        std::size_t array_len = 4 * (l3_cache_size / sizeof(double));
        // allocate arrays with default-initialized values inside
        auto array_A_ptr = std::make_unique_for_overwrite<double[]>(array_len);
        auto array_B_ptr = std::make_unique_for_overwrite<double[]>(array_len);
        auto array_C_ptr = std::make_unique_for_overwrite<double[]>(array_len);
        // each thread owns its own data in its RAM portion
        #pragma omp parallel for schedule(static)
        for (std::size_t index = 0; index < array_len; index ++){
            array_A_ptr[index] = 1;
            array_B_ptr[index] = 1;
            array_C_ptr[index] = 1;
        }
        double GB = 1e9;
        double constant = 3.0;
        // computation
        // trial is a cheap insurance
        for (std::size_t trial = 0; trial <= 10; trial ++){
            // kernel: copy
            double start_copy = omp_get_wtime();
            std::uint64_t copy_num_bytes_accessed = 0;
            #pragma omp parallel for schedule(static) reduction(+: copy_num_bytes_accessed)
            for (std::size_t index = 0; index < array_len; index ++){
                // read 8 bytes and write 8 bytes --> access 16 bytes
                array_C_ptr[index] = array_A_ptr[index];
            }
            copy_num_bytes_accessed += 16 * array_len;
            double end_copy = omp_get_wtime();
            double copy_elapsed_time = end_copy - start_copy;
            double copy_bandwidth = static_cast<double>(copy_num_bytes_accessed / GB) / copy_elapsed_time;
            if (trial > 0) std::cout << cur_num_threads << ',' << "copy" << ',' << trial << ',' << copy_bandwidth << '\n';
            // kernel: scale
            double start_scale = omp_get_wtime();
            std::uint64_t scale_num_bytes_accessed = 0;
            #pragma omp parallel for schedule(static) reduction(+: scale_num_bytes_accessed)
            for (std::size_t index = 0; index < array_len; index ++){
                // read 8 bytes and write 8 bytes --> access 16 bytes
                // do one computation --> compiler will not use optimizing tricks
                array_B_ptr[index] = constant * array_C_ptr[index];   
            }
            scale_num_bytes_accessed += 16 * array_len;
            double end_scale = omp_get_wtime();
            double scale_elapsed_time = end_scale - start_scale;
            double scale_bandwidth = static_cast<double>(scale_num_bytes_accessed / GB) / scale_elapsed_time;
            if (trial > 0) std::cout << cur_num_threads << ',' << "scale" << ',' << trial << ',' << scale_bandwidth << '\n';
            // kernel: add
            double start_add = omp_get_wtime();
            std::uint64_t add_num_bytes_accessed = 0;
            #pragma omp parallel for schedule(static) reduction(+: add_num_bytes_accessed)
            for (std::size_t index = 0; index < array_len; index ++){
                // read 16 bytes and write 8 bytes --> access 24 bytes
                array_C_ptr[index] = array_A_ptr[index] + array_B_ptr[index];
            }
            add_num_bytes_accessed += 24 * array_len;
            double end_add = omp_get_wtime();
            double add_elapsed_time = end_add - start_add;
            double add_bandwidth = static_cast<double>(add_num_bytes_accessed / GB) / add_elapsed_time;
            if (trial > 0) std::cout << cur_num_threads << ',' << "add" << ',' << trial << ',' << add_bandwidth << '\n';
            // kernel: triad
            double start_triad = omp_get_wtime();
            std::uint64_t triad_num_bytes_accessed = 0;
            #pragma omp parallel for schedule(static) reduction(+: triad_num_bytes_accessed)
            for (std::size_t index = 0; index < array_len; index ++){
                // read 16 bytes and write 8 bytes --> access 24 bytes
                // real stress test with math operation
                array_A_ptr[index] = array_B_ptr[index] + constant * array_C_ptr[index];
            }
            triad_num_bytes_accessed += 24 * array_len;
            double end_triad = omp_get_wtime();
            double triad_elapsed_time = end_triad - start_triad;
            double triad_bandwidth = static_cast<double>(triad_num_bytes_accessed / GB) / triad_elapsed_time;
            if (trial > 0) std::cout << cur_num_threads << ',' << "triad" << ',' << trial << ',' << triad_bandwidth << '\n';
        }

    }
    catch (const std::exception& e){
        std::cerr << "Error: " << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}