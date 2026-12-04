#include <iostream>
#include <vector>
#include <cstdint>
#include <chrono>
#include <string>
#include <exception>
#include <fstream>
#include <filesystem>
#include <format>
#include <cctype>
#include <cstdlib>

namespace fs = std::filesystem;

// generate a random 64-bit number by bit shifting
std::uint64_t rand_xorshift64(std::uint64_t cur_num){
    cur_num = cur_num ^ (cur_num << 13);
    cur_num = cur_num ^ (cur_num >> 7);
    cur_num = cur_num ^ (cur_num << 17);
    return cur_num;
}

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

// run until being halted
int main(int argc, char* argv[]){
    try{
        std::size_t buffer_size = 3 * get_l3_cache_size();
        std::vector<std::uint64_t> num_list(buffer_size / 8, std::uint64_t());
        for (std::size_t index = 0; index < num_list.size(); index ++){
            num_list[index] = index;
        }
        std::uint64_t rand_index = 1;
        std::uint64_t cur_sum = 0;
        auto start_time = std::chrono::steady_clock::now();
        auto duration = std::chrono::seconds(120);
        while (std::chrono::steady_clock::now() < start_time + duration){
            /*
                cur_rand_num is stored in register
                --> CPU can compute the next random number --> next index 
                within just a few cycles rather than taking data 
                from the RAM and look for the next address, which can 
                take hundreds of cycles.
            */
            std::size_t i = 0;
            while (i < (1 << 20)){
                std::size_t next_number = rand_xorshift64(rand_index);
                rand_index = next_number;
                std::size_t next_index = static_cast<std::size_t>(next_number % num_list.size());
                std::uint64_t next_element = num_list[next_index];
                cur_sum = cur_sum + next_element;
                i ++;
            }
        }
        std::cout << "Sum: " << cur_sum << '\n';
    }
    catch (const std::exception& e){
        std::cerr << "Error: " << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}