#include "utils.h"

std::uint64_t tsc_start_helper(){
    _mm_lfence();
    std::uint64_t ticks = __rdtsc();
    _mm_lfence();
    return ticks;
}

std::uint64_t tsc_end_helper(unsigned int* aux){
    std::uint64_t ticks = __rdtscp(aux);
    _mm_lfence();
    return ticks;
}

void* alloc_buffer(std::size_t num_bytes, page_mode mode){
    std::size_t big_page_size = 2 * 1024 * 1024;
    num_bytes = (num_bytes / big_page_size + (num_bytes % big_page_size == 0)) * big_page_size; 
    void* buffer{};
    if (mode == page_mode::small){
        buffer = mmap(  
                        nullptr,
                        num_bytes,
                        PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS,
                        -1, 
                        0
                    );
        if (buffer == MAP_FAILED){
            throw std::runtime_error("failed to allocate buffer");
        }
        // no big page backed
        if (madvise(buffer, num_bytes, MADV_NOHUGEPAGE) != 0){
            throw std::runtime_error("failed to prevent big page backing");
        }
    }
    else if (mode == page_mode::huge){
        buffer = mmap(
                        nullptr,
                        num_bytes,
                        PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_HUGE_2MB,
                        -1, 
                        0
                    );
        if (buffer == MAP_FAILED){
            throw std::runtime_error("failed to allocate buffer");
        }
    }
    else throw std::invalid_argument("Invalid page mode");
    return buffer;
}

void free_buffer(void* buffer_ptr, std::size_t num_bytes){
    std::size_t big_page_size = 2 * 1024 * 1024;
    num_bytes = (num_bytes / big_page_size + (num_bytes % big_page_size == 0)) * big_page_size; 
    if (munmap(buffer_ptr, num_bytes) != 0){
        throw std::runtime_error("failed to de-allocate buffer");
    }
}

std::pair<std::size_t, std::size_t> count_huge_page_kb(){
    std::size_t anon_huge_pages{SIZE_MAX};
    std::size_t private_hugetlb{SIZE_MAX};
    // read the file /proc/self/smaps_rollup and get the data
    fs::path file_path{"/proc/self/smaps_rollup"};
    std::ifstream file_stream{file_path};
    if (!file_stream.is_open()){
        throw std::runtime_error(std::format("Can not open file {}", file_path.string()));
    }
    std::string line{};
    while (std::getline(file_stream, line)){
        if (line.starts_with("AnonHugePages")){
            std::stringstream ss{line};
            // discard everything upto ':'
            ss.ignore(std::numeric_limits<std::streamsize>::max(), ':');
            // discard leading whitespace and get the value
            ss >> anon_huge_pages;
        }
        else if (line.starts_with("Private_Hugetlb")){
            std::stringstream ss{line};
            // discard everything upto ':'
            ss.ignore(std::numeric_limits<std::streamsize>::max(), ':');
            // discard leading whitespace and get the value
            ss >> private_hugetlb;
        }
    }
    if (anon_huge_pages == SIZE_MAX || private_hugetlb == SIZE_MAX){
        throw std::runtime_error("failed to read all data from smaps_rollup");
    }
    return {anon_huge_pages, private_hugetlb};
}