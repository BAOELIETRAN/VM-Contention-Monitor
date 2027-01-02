Phase 1:
- WSL:
    - windows subsystem for linux
    - let users run a real linux kernel directly inside Windows
- Hypervisor:
    - a software (lie between hardware and operating system) that can create and run VMs by splitting the current computer's resources into multiple isolated environments. 
- WSL and shared VMs give misleading timing for a job:
    - WSL2:
        - run linux inside a hidden virtual machine in Windows.
        - --> Windows decides when anything is run.
        - hardware counters are limited.
        - everything is just a virtualization --> Windows decide everything + our run on WSL will have overhead.
    - Shared cloud VMs:
        - put strangers on the same cache and memory bandwidth, and hypervisor can take the current VM's CPU time.
        - --> fighting for resources.
    --> noisy numbers we can't explain + performance variability.
- perf:
    - perf-events = event-oriented observability tool --> help for performance monitor and troubleshooting.
        - hardware events
        - software events
        - ... (many more kinds of events)
    - commands types:
        - listing events
        - counting events
        - profiling
        - static tracing
        - dynamic tracing
    - need symbols and stack traces to get the most out of perf.
        - symbols map raw memory addresses to readable functions and variable names.
    - stack traces:
        - always compile with frame pointers.
        - without it, we will see incomplete stacks from perf_events.
        - frame pointer = CPU register storing address of the stack frame of the current function.
    - dynamic tracing:
        - harder to use.
        - can be enabled on a live system without restarting anything.
    - we can visualize data from perf using flame graph.
    - perf can collect hardware counters, which are registers in CPU tracking low-level hardware events during program execution.
        - e.g. # of instructions executed, clock ticks, # of instructions per cycle, ...
    - perf needs to have permission to read hardware counters.
        - error: <not supported>
        - fix: drop the sudo requirement:
            cat /proc/sys/kernel/perf_event_paranoid        # probably 3 or 4
            echo 'kernel.perf_event_paranoid=1' | sudo tee /etc/sysctl.d/99-perf.conf
            sudo sysctl --system
            perf stat -e cycles,instructions ls            # should now work without sudo
    - CPU has different types of cores:
        - P-cores: powerful cores for high-performance computing.
            - every p-cores have its own L2 cache.
        - E-cores (atom): low-power cores for energy efficiency and basic tasks.
            - all e-cores share a L2 cache.
    --> a task can be run on different cores at different time --> can pin a task so that the perf profile is static.
- Instruction-level parallelism:
    - a single CPU core.
    - instruction pipelining:
        - to execute an instruction, CPU needs to do some works:
            - fetching a chunk of machine code from memory.
            - decoding it and split into instructions.
            - executing those instructions.
            - writing the results back into registers.
        - --> this whole sequence is long and can take many cycles.
        - --> to hide latency, modern CPUs use pipelining = after the instruction passes through the first stage, CPUs will process the next one right away.
    - main performance indicator for CPU = cycles per instruction (CPI)
    - in a traditional pipeline, stages are overlapped, and a new instruction can finish every single clock cycle.
        --> 1 cycle per instruction --> base CPI = 1.
    - we can achieve CPI < 1 by adding more execution units (resources) into one single core --> more instructions per cycle.
        - e.g. one core has 3 ALUs, 2 floating point units, ...
        - this is cheaper than adding more additional core.\
        - superscalar.
    - superscalar processor only works if instructions are independent.
    - CPU has a buffer to keep upcoming instructions, as soon as the required data for the instruction is ready and a processing unit is free, CPU will run it.
    - pipelining increases the throughput of the system but not the latency as an instruction still needs that amount of steps to be finished.
    - pipeline hazard:
        - when the next instruction can not execute on the following clock cycle.
        - structural hazard = when 2 or more parts of instructions need the same part of CPU.
        - data hazard = when the current instruction needs to wait for an operand to be computed from some previous step.
        - control hazard = when a CPU can't tell which instructions it needs to execute next.
        - solution - pipeline stall:
            - if an instruction is congested, stop all other instructions coming after it until it is resolved.
            - structural hazard = wait until the execution unit is ready.
            - data hazard = wait until the required data is computed.
            - control hazard = flush the entire pipeline and start over.
    - branching:
        - CPU will start to execute the branch that it guesses to be more likely to be run.
            - in order to be able to guess, out of all branches it ran before, it computes statistics about them and recognizes pattern overtime.
        - wrong prediction = control hazard = flush the whole pipeline.
        - correct prediction = pay almost nothing.
        - volatile in C++ = require the compiler to generate instructions that read from and write to memory on every single access.
        - branch prediction can happen as we breaks instructions into stages and use pipelining on them (even though instructions are fetched in a sequence).
        - branch prediction process:
            - CPU uses pipelining to fetch instructions.
            - when the CPU fetches a conditional branch instruction (e.g. if (...)), it will use educated guess to guess whether that if condition is true or false:
                - true = fetch the instructions inside that if block into the pipeline and execute them.
                - false = fetch the instructions inside the else block into the pipeline and execute them.
            - when the conditional branch instruction is fully executed:
                - if the result is true --> big win.
                - if the result is false --> flush the whole pipeline and fetch + execute instructions in the correct block.
    - branchless programming:
        - e.g.
            ```
                int sum = 0;
                for (int num = 0; num < 100; num ++)
                    sum += (num < 50) * num;
            ```
        - or we can use ternary operator: sum += (num < 50)? num : 0;
        - we can use predication to avoid costly branch misprediction.
            - but the CPU needs to compute both the "if" and "else" outcomes before picking the winner.
            - usually, the double work wastes ALU cycles.
        - branch prediction has control hazard, and predication has data hazard.
    - latency = how many cycles to finish one instruction.
    - throughput = how many instructions, on average, can be executed per cycle.
    - modern CPUs are superscalar ==> multiple execution units on a single core.
        - --> to speed up the process, we can divide the work across those execution units.
        - ![alt text](image/cpu_1acc.png)
        - ![alt text](image/cpu_2acc.png)
- Here is how to use perf to show # of cycles, instructions, and branch misses on powerful core:
    ```
        perf stat -e cycles,instructions,branch-misses ./branch.exe
    ```
- branchless code is slower than branched code when the branch is easy to predict, and faster when the branch is harder to predict.
- __attribute__ is used in C++ to convey special information to compiler.
- with branchless, there is never a wrong guess --> never a flush. (as the computation for the condition is computed, and the result can be used for both cases -- e.g. sum += (num < 50) * num) 
- CPU frequency scaling:
    - OS scales CPU frequency up or down in order to improve performance or save performance.
    - CPUFreq is a sub-system in kernel that can dynamically adjust the frequency of the CPU while running, and it has 2 layers:
        - scaling governors = execute algorithms to compute the desired CPU frequency.
            - performance governor = run the CPU at max frequency.
            - ondemand = adjust the CPU frequency dynamically according to current load (jump straight to a frequency to handle the load).
            - conservative = like ondemand but more gradually (increase frequency slowly until the load is hanled).
        - scaling drivers = interact with CPU directly + apply the CPU freq requested from scaling governors.  
    - intel_pstate = a driver in Linux kernel for Intel CPUs that can adjust CPU's clock speed (frequency) and electrical votage in real time.
        - to prevent the CPU from entering turbo state = echo 1 > /sys/devices/system/cpu/intel_pstate/no_turbo
- Pinning a process to specific CPU cores in Linux, use:
    - taskset -c <core-list> <command> (for a new program).
    - taskset -c <core-list> -p <PID> (for an already running process).
- source and bash:
    - source = run the program in the current shell process.
    - bash = a new shell process is spawned to run the program and close once its done.
- for running bash script, anything we add after the file name is an argument
    - file name is $0
    - --> arguments start from $1
- if we use relative path in bash script, it will be resolved to the directory we are currently running the script.
- import pandas as pd == giving the short nickname pd for pandas library.
- ubuntu blocks pip install system-wide --> use virtual environment to run python.
    - activate virtual env = source .venv/bin/activate
    - record what we installed = pip freeze > requirements.txt
- branch predictor training is not transferred across different CPU cores --> if a program is run on multiple cores --> the branch predictor training for it will be restarted on the new core --> add more runtime.
    - --> run a program on different nodes will cause overhead (e.g. take data about the program from a cache of this node to the cache of the other node) + new branch predictor training.
    - --> bad for performance.
    - --> pin the program on 1 core. (e.g. taskset -c core_id)
- to reduce performance variability and increase performance, set the scaling governor = performance governor --> run at max CPU frequency.
    - to see all governors that the machine support:
        ```
            cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_available_governors
        ```
    - to see what governor that the machine is using:
        ```
            cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor
        ```
    - to set the performance governor to one core (core 0): 
        ```
            sudo cpupower -c 0 frequency-set -g performance
        ```
    - to undo it:
        ```
            sudo cpupower -c 0 frequency-set -g powersave
        ```
- with turbo, the core can run the program at a frequency that is higher than its normal speed range, but it needs to depend on the temperature --> not steady --> should turn turbo off.
    - turn turbo off:
        ```
            echo 1 | sudo tee /sys/devices/system/cpu/intel_pstate/no_turbo
        ```
    - turn turbo on:
        ```
            echo 0 | sudo tee /sys/devices/system/cpu/intel_pstate/no_turbo
        ```
- frequency = cycles per second | 1 Ghz = 1 billion cycles per second.
- as we turn off turbo, the CPU will run with the base frequency --> less # of cycles per second but steadier.
- with turbo on:
    - peak runtime = 1.6 ns per element
    - peak frequency = 4.7 Ghz = 4,700,000,000 cycles per sec
    - --> # of cycles per element = 1.6 x 10^-9 x 4.7 x 10^9 = 7.52 cycles per element
- with turbo off:
    - peak runtime = 3.3 ns per element
    - peak frequency = 2.2 Ghz = 2,200,000,000 cycles per sec
    - --> # of cycles per element = 3.3 x 10^-9 x 2.2 x 10^9 = 7.25 cycles per element
- --> # of cycles per element is roughly the same.
- --> same amount of work to be done, but each step is longer without turbo.
- --> turbo changes how long each cycle lasts, not the amount of work we need to finish a job.
- --> we want the steadier baseline for this project as it will help us detect the contentsion easier. (e.g. a sudden jump from a steady line)

Phase 2:
- cache:
    - write through = data is written to both the cache and RAM at the same time.
    - write back = data is written to cache first, then it would be written to RAM later.
- memory hierarchy:
    - register
    - L1 cache (private)
    - L2 cache (private/shared)
    - L3 cache (shared)
    - RAM
    - Disk
    - the layers that are closer to the CPU are faster but smaller in size.
- when the CPU needs to process data, it does not just pull it straight from RAM or from disk. Data will move through a series of caches (L3 --> L2 --> L1)
- here is the process of bringing data from the RAM:
    - CPU first check all of its caches and does not see the data in any of the cache --> cache miss.
        - look at L1 - miss.
        - ask L2 - miss.
        - ask L3 - miss
        - --> ask memory controller to read data from RAM.
        - (each level is asked only after the one above it misses)
    - Then, data (with locality) from RAM will be brought to L3 cache, then L2 cache, then L1.
    - Then, the data is sent from L1 cache into CPU registers --> ready to be used.
- here is how data is written back to RAM:
    - when CPU is done computing the data (or using the data without modifying it), it will write the value back to L1 cache and mark the data as "dirty".
    - "dirty" = the data has been changed, and the version in RAM is old.
    - when the L1 cache is filled up:
        - if the data is clean --> the controller would not waste time or memory bandwidth to bring it to L2 --> L1 will overwrite that data with the new data --> the old clean data is erased.
        - if the data is not clean --> kick to L2 cache, then kick to L3 cache (if L2 cache is full), and then kick to RAM (if L3 cache is full).
- metrics:  
    - latency = time delay between the exact moment that the CPU requests a piece of data to the moment that data arrives in the CPU register.
    - bandwidth = total amount of data that can flow through the physical wire between a memory layer and the CPU over one second.
        - L1 cache --> CPU = 1000 GB/s
        - RAM --> CPU = 100 GB/s
- if the size of the array is small (fit to cache 1) --> CPU can take the whole array and do computation.
- if the size is bigger than the cache --> it get split between caches and RAM --> CPU needs to spend more time to fetch before doing any computation.
- besides read and write, the data can be:
    - read only = its value is brought from L1 cache to CPU, but the data is still marked as "clean"
    - write only = the data is in L1 cache with address X (or being brought from RAM to L1 cache), CPU write back new data to address X and mark the data as "dirty"
- cache bypassing:
    - if we use non-temporal read/write, we are telling the CPU that we won't need the data we just accessed in the future.
    - --> data does not need to go through the cache hierarchhy.
    - for non-temporal writes:
        - data moves from CPU registers into the Write Combining Buffer (WCB), which can merge smaller writes into a bullet 64-byte block.
        - Once full, WCB flushes the block directly to RAM.
    - for non-temporal reads:
        - data is fetched from RAM into a temporary load buffer.
        - then the data from that load buffer will be handed straight to CPU registers.
    - bypassing the cache is good if we will not look at it again for a long time.
- cache line = smallest fundamental unit of data transfer between RAM and CPU.
    - standard cache line size is 64 bytes.
    - at one time, CPU will fetch block(s) of data with size of 64 bytes from RAM to CPU.
    - --> modern CPU fetch memory in chunks of 64 bytes.
    - ![alt text](cache_line.png)
    - in this image, we can see that for K = 1 --> 16, we will have same runtime, but when K > 16, the runtime reduces:
        - a cache line contains 64 bytes --> 16 ints.
        - for K = 1 --> 16, we need to access every cache line.
        - but for K = 32, we can skip the second cache line and access the data in the third cache line.
        - --> less cache line is brought to the cache --> better performance.
        - (same thing with K > 32)
- instruction-level parallelism:
    - in this code snippet:
        ```
            int steps = 256 * 1024 * 1024;
            int[] a = new int[2];
            // Loop 1
            for (int i=0; i<steps; i++) { a[0]++; a[0]++; }
            // Loop 2
            for (int i=0; i<steps; i++) { a[0]++; a[1]++; }
        ```
    - the performance of loop 2 is better than that of loop 1:
        - the whole array a is in cache (spatial locality)
        - in loop 1, a[0] will be handled in sequence (first add, then second add)
        - in loop 2, a[0] and a[1] will be handled at the same time (pipeline style).
- cache associativity:
    - direct mapped cache:
        - 1 memory chunk is assigned to a slot in the cache using index.
        - 2 memory chunks are mapped to the same slot --> they can not be stored simultaneously in the cache.
    - n-way set associative cache:
        - 1 memory chunk can be stored in any one of the N particular slots in the cache.
            - the cache is split into cache sets, with each set contains N slots.
            - a memory chunk will be assigned to a set, and it can use any slot inside that set.
    - fully associative cache:
        - 1 memory chunk can be stored in any slot in the cache.
    - less severe than others in terms of affecting performance.
- false cache line sharing:
    - cache coherence:
        - each CPU core will have its own L1 cache.
        - if core 1 and core 2 load the same data into their L1 caches:
            - core 1 modifies it --> copy of core 2 will be outdated.
            - --> core 1 will send an invalidate message to core 2 telling core 2 to drop that data.
    - granularity catch:
        - hardware track the data status by the 64-byte cache line.
        - --> core 1 and core 2 bring 1 copy each of a cache line to their L1 caches, then modify data inside those cache lines.
        - even though core 1 and core 2 handle different data on that cache line:
            - if core 1 modify the data --> the whole cache line in core 2 will be outdated.
    - consequence:
        - as core 2 needs to invalidate the whole cache line while the data its handling is not really outdated.
        - --> false sharing 
    - e.g.
        - in this code snippet:
            ```
                private static int[] s_counter = new int[1 024];
                private void UpdateCounter(int position)
                {
                    for (int j = 0; j < 100000000; j++)
                    {
                        s_counter[position] = s_counter[position] + 3;
                    }
                }
            ```
        - run the code snippet on 4 different threads with 4 different params.
        - when param is 0,1,2,3 the runtime is 4.3 secs.
        - when param is 16,32,48,64 the runtime is 0.28 secs.
        - the reason is positions 0,1,2,3 are likely on the same cache line --> only one core can use it at a time.
        - but for bigger positions, data are on different cache lines --> each core can work on 1 cache line at a time.
- hardware is unpredictable --> variety in performance.
- lscpu --caches (or lscpu -C) shows a table of the CPU's cache information (e.g. cache level + other hardware architecture details).
    NAME ONE-SIZE ALL-SIZE WAYS TYPE        LEVEL  SETS PHY-LINE COHERENCY-SIZE
    L1d       48K     320K   12 Data            1    64        1             64
    L1i       64K     512K   16 Instruction     1    64        1             64
    L2       2.5M      14M   10 Unified         2  4096        1             64
    L3        12M      12M   12 Unified         3 16384        1             64
    - L1d = L1 data cache - storing data.
    - one size = size of one cache.
    - all size = size of all that cache combined.
    - sets and ways = a cache is divided into multiple sets, and in each sets there are multiple ways.
- spatial locality:
    - within one cache line:
        - if data x from the cache line A is requested, then CPU will bring all the nearby data inside that cache line into cache.
        - CPU also fetches the adjacent cache lines:
            - but this will only happen when the CPU sees us reading cache lines in a pattern. 
            - then, it will grab a few cache lines ahead of time -- but staying within a 4KB page boundary.
- to make a template struct have size of 64 bytes --> we use explicit padding + static_assert to check the size at compile time.
- alignas(64):
    - is a C++11 specifier that sets the alignment of an object to 64 bytes.
        - alignment:
            - a compile time constraint attached to a data type.
            - any object of this type must be placed at a memory address that ⋮ to its alignment.
    - the compiler will apply trailing padding:
        - it will add the padding to the current object so that the total size of the object is a multiple of the object's alignment.
        - as we set the alignment to 64 bytes --> if the object's size < 64 --> compiler will add trailing padding to make its size = 64.
    - as each instance has the size of 64 bytes --> each instance will be fit into 1 cache line.
    - sizeof() will return the size of object + any padding.
    - internal padding (between members):
        - the compiler add padding to each member so each individual member can start at an offset ⋮ to its alignment.
        - e.g.
            struct object{
                char a{};
                int b{};
                char c{};
            };
            - alignment of int = 4 --> needs to have offset ⋮ 4 --> add 3 bytes padding to a.
    - user-defined types (struct, union, class):
        - alignment of these types = largest alignment among its non-static data members.
        - e.g.
            struct object{
                char a{};
                int b{};
                char c{};
            };
            - as the largest alignment among all non-static members (a, b, and c) is 4 --> alignment of the struct is 4.
            - --> compiler needs to ensure that the size of the struct ⋮ 4.
            - as we already added 3 bytes to a, we will add 3 more bytes to c --> total size = 12 ⋮ 4.
- vector always stores its elements on heap -- and the elements are contiguous on the heap.
    - as each program is granted a virtual address space --> contiguous on virtual address space.
    - stack only stores data about the vector object itself.
- struct also has template instantiation -- compiler will create a real struct that matches with the type T the users define.
- if the buffer size is big, then data will be split between caches and RAM.
    - --> to measure wait time of CPU for an element --> need to measure time of running a lot of moves and average them.
- const pointer = const T* ptr --> can not point to any other thing.
- pointer to const = T* const ptr --> can not modify pointed value.
- the plot needs to show where the latency jumps --> need to add more sizes.
- $ in bash = tell the shell to evaluate the expression or replace a variable with its resulting value
- analysis of cache_phase.png:
    - as we can see in the graph, when the size of the buffer <= size of L1 cache, the buffer lies completely inside L1. The avg time to bring one element to CPU registers is stable with buffer size from 4KB to 32 KB.
    - but when the size of the buffer > size of L1 cache and <= size of L2 cache, there are jumps in avg time to bring one element to CPU registers.
    - when the size of the buffer is > size of L2 cache and <= size of L3 cache, the avg time rises pretty sharply. 
        - data needs to be brought from L3.
        - key idea: L3 cache is shared among cores --> it contains a variety of data, not just data of the buffer.
            --> the L3 cache contains less data of the buffer, and the rest of the buffer will be in RAM.
            --> the avg time to bring data into CPU will be slow.
        - besides, TLB is a cache of the page table:
            - size of TLB is small --> it can hold such amount of page address translations.
            - but buffer size grows big --> CPU needs to look at the page table more often to search for translation as TLB may not contain it.
            - --> make the avg time to bring data into CPU slow.
- prefetching:
    - it is good to prefetch data that is likely to be accessed next if its location can be predicted.
    - out-of-order execution:
        - CPU can look ahead in the code and execute later instructions if their operands are ready.
            - --> it can handle other instructions while the current one is stuck waiting, as long as the future instructions does not depend on the current stuck one.
        - e.g. (arr[x] is not in the cache, while y is already in the register)
            a = arr[x]
            b = a + 5
            c = y * 2
            d = c + 10
        - in-order CPU:
            - run instruction 1, but arr[x] is in RAM --> memory controller (integrated inside CPU) will fetch the RAM to take it, but it will take 200 cycles.
            - run instruction 2, which depends on the data of instruction 1 --> wait until data is ready.
            - after instruction 1 and 2 are finished, then instruction 3 is run, then instruction 4.
            - --> CPU's math units stay idle while waiting for data from RAM.
        - out-of-order CPU (hide latency):
            - run instr 1, and memory controller will fetch data from RAM.
            - run instr 2, CPU sees that it needs a, so CPU parks instr 2 in waiting area.
            - run instr 3, and y is already in register --> CPU executes instr 3 immediately.
            - then it runs instr 4.
            - when data is finally arrived from RAM, then CPU can finish instr 1 as well as wake up instr 2 and finish it.
    - implicit prefetching (hardware prefetcher):
        - a hardware prefetcher can detects our memory access pattern and prefetch data.
            - sad news: hardware prefetcher can only detect simple patterns.
        - e.g. 
            - if we access a[0], a[1], a[2], ... (iterating linearly through an array or stepping by a constant stride)
                - --> the hardware prefetcher will detect the pattern and automatically pull upcoming cache line into L1/L2 cache before the instructions even request them.
        - sequential prefetching = predict adjacent blocks.
            - e.g. when block B is accessed, the hardware will fetch blocks B + 1, B + 2, ...
            - usecase = lineary array scan.
        - stride prefetching = detect and predict any constan address gap between memory addresses.
            - track the address difference ("stride") between consecutive accesses.
                - if accesses are seperated by a distance S (A, A + S, A + 2S, ...)
                - --> the prefetcher will predict A + 3S next.
            - usecase = strided loop iteration.
    - explicit prefetching (software prefetching):
        - sometimes the access pattern is too irregular that hardware prefetcher can not predict.
        - if we know what address we will need to fetch in the future --> we can manually tell the CPU to fetch the cache line ahead of time (using __builtin_prefetch(&a[idx[i + 8]])).
- locality:
    - spatial locality = if we grab one item, we will likely need items sitting next to it soon.
    - temporal locality = if we use something right now, we will likely to use it again soon.
- cache probe = something to measure the cache.
- software is working with virtual address.
- hardware (CPU, RAM, ...) is working with real physical address.
- work flow:
    - when a software needs a data.
    - the CPU will need to find where that data on the physical memory.
    - first of all, the CPU will need to translate the virtual address of the data to physical address.
    - to do that, it will look up TLB:
        - if the data is mapped to a page that is already in TLB:
            - CPU will compute offsets to know the physical address of that data.
            - if the data is on cache --> CPU will use it.
            - if not --> CPU will need to fetch it from RAM and bring it to cache.
        - if the data is not in any page in TLB:
            - the CPU will look up the page table and get the translation for the physical page that the data lives in.
            - then, it uses the physical address of the page, and also updates the TLB, and compute offsets to know the physical address of the current data.
            - if the data is on cache --> CPU will use it.
            - if not --> CPU will need to fetch it from RAM and bring it to cache.
    - however, the size of TLB is limited, so if we have multiple data and those data are scattered across different pages, then the CPU needs to spend more time on page table to search for addresses --> more run time.
- size of a page = 4KB.
- analysis of cache_chase_all_mode.png:
    - as we can see, the time to bring one element to CPU would be smallest for sequential mode, then stride, and then biggest for random.
    - the reasoning is that if we access elements in order (e.g. sequentially or in stride), then the hardware prefetcher in the CPU can learn the access pattern, and then it will know what data to fetch even before we need it and bring it into cache.
    - --> thats why the time to load an element to CPU is smaller for sequential and stride.
    - but for our project, the purpose of the project is to identify whether any neighbor is contending for L3 cache:
        - since we are using probe to measure L3, we will want to set the size of buffer of the probe to <= the size of L3 cache.
        - and in the cache, we will run many laps --> data is accessed again and again (and we also need a warmup run to let every data to sit in the cache). 
        - if we use predictable pattern --> the CPU will know what data to fetch before hand --> it can bring it into cache and then CPU can access it from cache --> the load time would not change that much --> can not tell whether is there anyone using our cache.
        - but if we use random order --> then the CPU will not know what data to access next beforehand --> it needs to access data one by one.
            - if older data is kicked out of cache --> the load time will be suddenly higher as CPU needs to take it from RAM (no prefetching) --> a possibility that a neighbor VM is contending for L3.
        - --> thats why random order would be better for our probe.
    - cache probe is just one component of the whole project, and it can not speak for every cases (some cases the cache probe will be wrong).
- /bench is for experiments - learning and measuring, while /daemon is for the actual tool.
- cache associativity:
    - for these 2 snippets:
        ```
            for (int i = 0; i < N; i += 256)
                a[i]++;
        ```
        ```
            for (int i = 0; i < N; i += 257)
                a[i]++;
        ```
        - the second loop runs 10 times faster than the first one (due to cache associativity).
    - hardware cache:
        - fully associative cache:
            - background knowledge:
                - each byte in RAM has an address.
                - RAM is just a flat, continuous array of bytes.
                - cache logically slices RAM into 64-byte chunks. When it request a data, it always grab a chunk of 64 bytes.
                - if CPU requests a data from RAM:
                    - that data has address X (virtual).
                    - convert it into actual physical address.
                    - then it would split the address into 2:
                        - upper bits (tag) -- which 64-byte chunk on RAM containing this data?
                        - lower bits (offset) -- which byte inside that 64-byte chunk that the CPU needs?
                    - then the CPU check the cache (check each slot by its tag) to see whether the chunk is already brought into cache yet:
                        - if not --> take the chunk from RAM and get the requested data from that chunk.
                        - if yes --> just simply take the requested data from the chunk on cache.
            - in general, a tag is a physical address of the 64-byte chunk on RAM.
            - for a slot in cache, it has:
                - tag
                - valid bit -- indicate whether the slot actually holds real data or just startup garbage
            - CPU checks tags of all slots in parallel:
                - the incoming tag bits are sent to all slots on the cache.
                - each slot has its own hardware comparator that compares the incoming tag with its own tag --> if matches --> return 1.
                - if any slot returns 1 --> CPU takes data from that.
                - if none --> CPU take the 64-byte block from RAM and take needed data from that block.
            - what if all the cache are fully filled with blocks?
                - block(s) need to be kicked out.
                - using LRU policy to kick blocks out.
        - direct-mapped cache:
            - map each 64-byte block on RAM to a single cache line on cache.
            - kick out rule: for a slot on cache, if newer data that is assigned to that slot arrives --> old data in that slot got kicked out.
        - set-associative cache:
            - a middle ground between fully-associative cache and direct-mapped cache.
            - it groups slots on cache into sets:
                - a 64-byte chunk from RAM is assigned to one set.
                - the chunk can live in any of the k slots (called ways) inside that set.
                - --> k-way set-associative cache.
            - look up and eviction:
                - an address is split into 3 fields (left --> right order): tag bits, index bits, and offset bits. 
                - index bits: to find what set on cache that the data belongs to.
                - then CPU will check all blocks in that set in parallel with tag.
                - if find --> use offset and get data from the found block.
                - if not find:
                    - if the set still has spaces --> bring 64-byte block from RAM to set.
                    - if not --> kick out LRU block and bring the 64-byte block from RAM to set.
            - although the cache still has a lot of empty spaces, but if data are competing for a set, a lot of cache misses can happen --> slow down the performance.
- analysis of l1_assoc_all_mode.png:
    - as we can see, if we access the cache lines in a way that they compete for a set in the cache, then newer data will kickout older data --> then if we want to access older data, it will be a cache miss --> need to take them from lower cache level and bring back to l1 cache. This cache miss happens even when the cache still has tons of empty places.
    - if we access data such that they are spread across sets in l1 cache, then the cache miss issue is less servere as older data and newer data will both likely to have places on cache.
    - --> the noisy neighbor does not need to fill in the whole cache to hurt us, it can just hit the same cache set we are using.
- benchmarking:
    - sometimes we need precise and low-overhead measurements as the code we want to profile only executes in a few hundred CPU cycles.
    - we need a way to read time directly from the hardware without leaving the user space:
        - on x86 system, we have rdtsc instruction -- which can give us near-zero-overhead access to the CPU's internal timestamp counter.
    - timestamp counter:
        - in the x86 architecture, every CPU has a special 64-bit counter, which is the timestamp counter (TSC), that got incremented some number of times per second.
        - if we read the value of the counter before and after the execution of a block of code --> we can tell how many cycles that code took to execute.
        - to read tsc:
            - we can use 2 instructions in x86: rdtsc and rdtscp.
    - out-of-order execution:
        - for accurate profiling, we need to handle out-of-order execution:
            - a CPU can handle multiple instructions in parallel.
            - it will look at a window of instructions in the instruction stream, identify independent instructions, and execute them in parallel.
            - suppose we have a window of instructions:
                                            I0, I1, I2, I3, rdtsc, I4, I5, I6, rdtsc,...
                - we want to profile instr I4 to I6.
                - but CPU can may execute rdtsc after I1, which means we will include I2 and I3 as well.
                - --> we need to tell the CPU that not to execute rdtsc out of its order + ensure that all the previous instructions are finished before executing rdtsc.
                - --> we need to serialize the instruction stream.
    - serializing the instruction stream:
        - the serializing instruction acts like a barrier:
            - all instructions before it need to be fully executed.
            - all instructions after it need to wait for it to finish executing.
        - there are few serializing instructions (blocking instructions) in the x86 architecture, including cpuid.
        - but cpuid creates a slight overhead, so using lfence instead.
            - cpuid is slow, and it is very slow on VM as it is a guaranteed vmexit.
        - lfence is a memory ordering instruction, but it serves the purpose of a barrier.
    - lfence:
        - lfence does not execute until all prior instructions have completed, and no later instruction begins execution until lfence completes.
    - rdtsc vs rdtscp:
        - rdtsc = read the TSC.
        - rdtscp = read the TSC + wait for earlier instructions to finish before reading.
    - lfence, rdtsc, and rdtscp are machine instructions.
    - e.g.
        ```
            #include <x86intrin.h>

            uint32_t cpuid;
            _mm_lfence();
            uint64_t start = __rdtsc();

            for (int i = 0; i < ITERS; i++) {
            // expensive loop body
            }

            uint64_t end = __rdtscp(&cpuid);
            _mm_lfence();
            uint64_t ncycles = end - start;
        ```
    - CPU frequency != TSC frequency --> 1 TSC tick != 1 cycle.
    - system calls are expensive -- it can take hundreds of cycles.
    - TSC frequency = how many times the timestamp counter goes up by one each second.
    - CPU frequency = how many clock cycles the core performs each second.
    - converting TSC ticks into nanoseconds is messy --> don't do it at all or let the OS do that.
    - if we need nanoseconds --> use clock_time or std::chrono.
        - they are not slow at all because they dont use system calls
        - instead, they use rdtsc under the hood and use a ratio at boot time to give the accurate nanoseconds.
- daemon/cache_probe:
    - first real component of the daemon.
    - a building block that the daemon will call every 100ms to answer "right now, how long does one load from my buffer take?"
        - when we use probe to access the buffer, its data will be brought into cache.
        - if there is another neighbor taking the cache --> some data of the buffer will be kicked out --> loadtime will be bigger next time.
    - as the gap between calls is 100ms --> the probe needs to run fast.
        - the cache probe will run for 1ms.
    - cache sizes of different machines are different --> let the caller decide the buffer size for cache probe.
    - setup and allocate the buffer is expensive, while measuring is cheap --> use class to put setting up into constructor --> the caller creates the class instance once --> the set up is done once.
    - don't restart to node 0 after each call, instead, let the call continue with where it left off last time.
        - e.g. 
            - if there are too many nodes that we can not iterate through them all in one call --> the rest of the buffer will never be iterated through.
            - thats bad because we will only iterate through the hot data --> if the rest got kicked out by the neighbor --> we will not know.
    - as L1 and L2 are private --> will not be used to detect neighbors.
    - L3 is shared --> will be used to detect neighbors.
    - do warmup in constructor only, don't do warmup in every call --> we will bring the whole buffer to cache --> can not test anything.
- static member of class in c++ = a member that we can call without instantiating a class instance.
- std::clamp(val, low, high) return:
    - if val < low --> low
    - if low <= val <= high --> val
    - if val > high --> high
- analyze probe_stability.log:
    - we run the cache_probe and store data of different metrics to see how is the machine running when it is quiet.
    - then, later on, if there is a neighbor coming in, there would be competition --> metrics (for shared cache L3) will be changed.
        - e.g. probe_stability.csv: 100 calls per buffer size.
            - median ns_per_load rises:
                - a few random spikes (interrupts, OS) barely move the median,
                because it is the middle value of the sorted results.
                - a neighbor evicts our buffer during the gap --> MOST calls get slower
                --> the middle value moves up --> the median rises.
            - cv_percent = across the 100 calls, how far a call typically is from the average,
            as a % of the average.
                - 1%: the calls are almost the same every time --> steady probe.
                - high (e.g. 30%): the calls vary a lot --> the neighbor evicts a different
                amount in each gap, or there are spikes.
                - careful: a few big spikes alone can also raise cv_percent
                --> always check it together with the median and the plot.
    - if the host runs other apps while running the cache probe also cause the changes in metrics.
        - the machine is not completely quiet as it has tons of other programs running, competing for shared resources like L3.
    - --> this cache probe can only provide the sign of the shared resource is being competed, not the final decision.
    - when we wait for 100ms between calls:
        - the computer uses the core to run other tasks.
            - --> buffer data in L1 and L2 got kicked out -->  the raise in time for the next load.
        - or if the core does not run anything 
            - --> the core will go to the deep sleep state --> to save power, CPU switches off the private caches of that core --> all data got kicked out.
        - fix: keep the core always busy with our program.
            - but this is not feasible for the daemon, as the daemon is a background helper --> can not keep the core all the time.
- some files in linux are read only --> read them with fstream with std::ios::in.
- shared last-level cache contention:
    - when multiple CPU cores compete for space and bandwidth in the shared L3 cache, evicting each other's active data.
- noisy neighbor cache interference:
    - a core can have a work such that it contains a lot of data in cache that is rarely used again, and that core streams that data into cache.
    - the victim's hot data get evicted as the aggressor pushes new data into the cache.
    - --> victim needs to pay for the L3 cache miss.
    - no benefit of keeping data of aggressor in cache, as they are rarely used again.
- bubble-up (google research):
    - on multi-core systems, we want to isolate the high-priority, latency-sensitive tasks with other tasks:
        - in the past, we over-provide computing resources to do that.
        - but doing that needs a lot of resource, rather; we need to find a way to predict performance degradation due to contention of shared resources.
    - bubble-up can predict the performance degradation due to the contention of shared resources.
    - tldr:
        - for latency-sensitive tasks, in the past, they will need to each of them in 1 server --> low resource utilization.
        - we want to put other jobs on those servers as well, but that can lead to noisy neighbor cache interference.
            - --> they buy new servers for those other jobs.
        - bubble-up solve that by predicting how much a batch job will slow down a latency-sensitive task before putting batch job on the same server with the task.
- thrasher:
    - build a thrasher running at the same time with the probe.
    - the thrasher needs to have buffer size > L3 cache --> it can keep bringing new data into cache --> can possibly kick data of the probe.
    - while the cache probe run 1ms and idle for 100ms, the thrasher runs non-stop.
    - also the thrasher needs to bring multiple data into cache at once --> can kick more probe's data out.
    - we can see the jump on the graph in avg load time.
    - assume off = only probe and on = probe + thrasher:
        - we will need to run a chain off-on several times (e.g. off-on-off-on-...) to better see the gap between each phase. (as background stuff can cause the gap to be hard to see --> run several times can help us better see it). 
    - if the size of buffer for the probe is too big (more than L3 cache size) --> eviction happens everytime --> adding another process (thrasher) won't change much -- can not show any clear gap in avg load time.
    - but because we also have background processes running --> if we want to see the gap --> the avg load time of thrasher need to be bigger than the probe's normal variation of the "off" phase.
        - e.g. off median is 105 with wobble of ± 15, then avg load time of thrasher can be 230 (> 105 + 15).
    - the probe: disturb as little as possible.
    - the thrasher: disturb as much as possible.
    - we want the thrasher to have multiple misses at the same time --> it can bring more cache lines to cache --> can kick more cache lines of probe out.
        - we will access number in random order.
        - if we access in sequential order --> the CPU will detect streaming --> it will evict thrasher's old data --> will not affect on the probe.
    - unsigned numbers in C++ when overflow are guaranteed to be wrapped around.
- analyze inference.png:
    - when we run the perf to see the % of cache misses when thrasher is on and off, it shows that cache misses is higher when thrasher is on --> good.
    - but one thing we did not expect is that the ns per load when thrasher is on is actually lower than that when the thrasher is off. It can be explained that when thrasher is off, CPU is in busy wait so it is still working hard (like the graph of "probe buffer 4MB shows"), but the CPU will bring new data after 100ms busy wait --> in the mean time caches do nothing, but we already pin the freqency for caches --> they will not be off --> likely: what after L3 are off: chip fabric and RAM --> slower load next time, while when the CPU runs both probe and thrasher at the same time, it needs to work continuously.
        - we can see that the graph of 1MB shows the trend we expected as size of buffer of 1MB --> it is inside L1 cache and L2 cache --> CPU does not need to go past L3 cache to get new data all the time.
        - --> CPU only needs to go pass L3 a few times to get data --> the median is fast.
        - 1 MB: slower with the thrasher on (9.45 --> 10.9 ns, in every on phase):
            - 1 MB fits in the probe core's own L2 --> most loads are L2 hits.
            - but the thrasher still evicts some probe lines from L2 (L2 misses 6% --> 14%):
                - the chip keeps a shared list (snoop filter) of which lines are in each core's L2.
                why: if one core changes a line, every other core holding a copy of it must be
                told, otherwise they would keep reading the old value (cache coherence).
                the list tells the chip which cores to notify.
                - rule: a line may only stay in an L2 if the list knows about it
                (an unlisted copy would never be updated --> wrong data).
                - the list has limited room; the thrasher's millions of lines fill it up.
                - to make room, the list drops entries, including entries for probe lines
                --> those lines must also be removed from the probe's L2 (back-invalidation).
                - (likely cause: Intel uses snoop filters like this, but doesn't publish
                the exact design of this chip.)
            - each miss costs ~3x an L2 hit, and every call (~40k loads) has more misses
            --> every call is slower --> the median rises.
            - --> "private" caches are not fully protected from a neighbor on another core.
    - tldr:
        - when the size of the buffer is too big for L3 --> the CPU needs to grab data from RAM most of the time anyway --> then the power-saving stuff will matter more because if the "above L3" stuff stays working hard --> taking data from RAM would be faster.
            - --> choosing the size of probe for contention monitoring must be careful.
        - the contention monitor can be fooled by power saving --> the contention monitor needs to detect power state as well.

Phase 3:
- STREAM benchmark triad:
    - STREAM = a program that test how fast data "streams" back and forth between the computer's RAM and CPU.
    - benchmark = a speed test to compare how fast different computers perform the exact same task.
    - triad = 3 large lists of numbers.
    - tldr of what the term is:
        - STREAM benchmark triad is a speed test that measure how quickly a CPU can pull numbers from 2 lists in RAM, do a quick calculation on them, and save answers into a third list.
        - the list's size is millions --> CPU needs to constantly read from and write to RAM.
- memory-level parallelism (MLP):
    - the ability of a processor to handle multiple memory operations at the same time.
    - rather than waiting for 1 slow trip to RAM, CPU overlaps several requests to RAM (cache misses) in flight so their wait times overlap rather than stack up.
    - the number of concurrent memory operations is large but limited.
        - number of concurrent memory operations of a memory type (L1, L2, L3, RAM)  = time to fetch a cache line in that memory (latency) * number of cache lines can be fetched from that memory per second (bandwidth)
    - we don't always get to the max possible level of memory parallelism, but for most applications, a dozen concurrent requests are more than enough.
- Intel Memory Latency Checker:
    - a tool to measure memory latencies and bandwidth + how they change with increasing load on the system.
    - it is hard nowadays to measure the memory latencies for intel chips as they have h/w prefetcher --> Intel MLC will disable those to measure the latencies and will re-enable them when done measuring.
- RAM channel:
    - ![alt text](image/ram_channel.png)
    - is a highway connecting memory controller from CPU to RAM.
    - each channel can read X bit per beat from RAM --> dual channels can read 2*X bits from RAM.
        - --> a channel is used to define how much data can be read/write from/to RAM per transfer.
    - each channel works independently.
- phase 2 focuses on the latency, now phase 3 focuses on bandwidth:
    - phase 2: noisy neighbor will increase the avg_ns_load_time of cache probe.
    - phase 3: noisy neighbor will let cache probe load less data at a time from memory (as each memory only has a fixed number of memory operations at a time).
- stream.cpp:
    - use to measure the total bandwidth (GB/s) that this machine has.
    - measure bandwidth of each core can have and how it is changed when more cores are added.
    - todo:
        - time the work of parallel region and take the total number of bytes accessed and divide by that --> GB/s.
        - if we want to see how the avg bandwidth of each thread changes, we can take total bandwidth at each point / number of threads at that point.
        - each thread needs to have an equal amount of array portion as we will time the program until the last thread finishes. 
            - --> if any thread has bigger portion --> other threads will sit idle to wait for it --> wrong division by time at the end.
        - repeat each kernel 10 times to skip the warmup + report best and median.
        - kernels: copy, scale, add, triad.
        - use openMP.
- a core can not use all the bandwidth of modern memory, even if there is only 1 core running -- each core has a physical limit.
- NUMA:
    - one machine, several nodes, with each node has its own cores and its own portion of RAM (can assume 1 node = 1 core = 1 thread).
    - any core can access to the whole RAM, but accessing to its own RAM portion is faster than accessing other portions.
- first touch:
    - a page lands in RAM portion of whichever thread writes it first (allocating it does not decide it).
- --> fill the arrays in parallel, with each thread writing the same chunk it will use later --> each thread's data will sit on its own RAM portion.
- to solve first touch problem, we need to use default initialization, not zero or value initialization.
    - --> for std::vector, use std::make_unique_for_overwrite.
- omp_get_max_threads() = return the upper bound of how many threads OpenMP can use in the next parallel regions. (it will read OMP_NUM_THREADS)
- omp_get_num_threads() = return the number of threads that are currently executing the parallel region.
- cores are the ones to compete for bandwidth.
- memory request can only happen when it runs on a core.
    - --> to simulate concurrent memory request, pin 1 logical thread to 1 core.
- since one thread will not use up all the memory bandwidth, all threads can also not be able to use up all the memory bandwidth.
    - --> stream.cpp may only give a rough result of total bandwidth of the system.
    - but on a server with tons of cores, they can use up all bandwidth --> stream.cpp can give a correct result.
- analyze stream.png:
    - bandwidth of 1 core ~ 20 GB/s ~ 20% of real max (MLC ~ 100 GB/s) or ~15% of theoretical.
    - --> one core can mostly not consume all the bandwidth --> if we want to make the probe having less bandwidth to use, then the bandwidth aggressor needs to use multiple cores.
    - the total bandwidth saturates around 7 cores at ~ 65 GB/s. (MLC: 94 - 102 while theoretical: 136.5) 
    - why per-thread bandwidth falls:
        - all cores share the same channels.
        - more cores --> more requests arriving at RAM once --> requests start to queue.
            - bandwidth = # of data can be moved per unit of time.
            - --> requests start to queue --> for a unit of time, for each core, less requests can be handled --> reduced per-thread(core) bandwidth.
    - why total bandwidth still increases:
        - total bandwidth = number of cores * per-core bandwidth.
        - each core can not use all the available bandwidth --> when more cores are added, they still have bandwidth to use --> total bandwidth increases.
- measure memory bandwidth short burst non-temporal stores:
    - measure how much bandwidth one core gets in a ~1ms burst.
        - if the number drops --> a neighbour is taking bandwidth.
    - non-temporal stores: 
        - tells the CPU that this data will not be used soon.
        - --> CPU accumulates writes into WCB and pushes 64-byte writes directly to RAM.
    - short burst:
        - the daemon calls the probe every ~100ms, and each call streams for ~1ms.
        - why short burst but not continuous:
            - probe is a sensor, not workload.
            - --> it will run all the time inside the VM, next to real programs, so it has to be cheap and quiet.
    - purpose:
        - measure bandwidth of a core every time --> decrease --> likely a neighbor contending for bandwidth.
        - every core spreads its traffic across all channels.
        - memory controller and channels are shared by every cores --> congestion happens to every cores that use memory.
        - --> we will run one probe on one fixed core as a core is enough to see the congestion.
        - normal laptop has 1 memory controller.
    - tldr:
        - all cores share one memory controller and all its channels, so the more cores stream at once, the less each gets (as requests are queued). The probe is a short, cheap sensor that measures one core's share; it doesn't compete as a workload.
- normal store vs non-temporal store:
    - normal store:
        - e.g. arr[i] = 1.
        - 1 read operation: bring the whole cache line from RAM to cache.
        - modify the data on cache (arr[i] = 1) --> the cache line now is dirty.
        - 1 write operation: write back the whole line to RAM later.
        - --> cost 1 read op + 1 write op.
    - non-temporal store:
        - CPU will put the write data into WCB, and when a 64-byte block in WCB is filled, WCB will flush it to RAM.
    - address of element(s) CPU wants to modify is not a problem, as we need to use TLB or page table to know the address of the element(s) beforehand.
- bw_probe:
    - NT write a stream of data to WCB --> no read ops + not using cache --> does not need random order to prevent prefetcher.
    - when the bandwidth is contended --> some write requests are queued --> lower GB/s (bandwidth).
    - not using cache --> no need to worry about prefetcher --> no need to use linked list for buffer.
    - in front of the RAM, there is a 8MB memory-side cache.
        - --> it sits between WCB and RAM.
        - so the writes from WCB may come to the memory-side cache, not coming straight to the RAM.
        - --> if the buffer size is way bigger than the cache's size --> most writes will end up in RAM.
- RAM and cache exchange data in whole lines --> 64-byte data transfer.
- WCB also sends data to RAM in 64-byte blocks.
- each core has its own WCBs:
    ┌───────────────────────── CPU ─────────────────────────┐
    │ Core 0: registers, L1, L2, WCBs ─┐                    │
    │ Core 1: registers, L1, L2, WCBs ─┼─→ memory           │   
    │ Core 2: registers, L1, L2, WCBs ─┤   controller ══════╪══ memory channels (shared) ══→ RAM
    │ Core 3: registers, L1, L2, WCBs ─┘   (queue)          │
    └───────────────────────────────────────────────────────┘
    - go straight to RAM = skip the caches.
    - NT or with caches -- still need to go through memory controller.
    - memory controller = translator and traffic manager between the cores and the RAM chips.
    - --> memory controller queuing the requests from caches and/or WCBs --> if too many requests --> they are queued --> each core got less bandwidth.
    - this bw_probe is just a sensor for one symptom, it can not guarantee there is a noisy neighbor taking resources as bandwidth can be reduced due to a variety of reasons.
- NT writes:
    - CPU has different registers, and each has differen size and usage.
        Registers	    Size	Used for	                    C++ type
        rax, rbx, ...	8 B	    normal integers and pointers	int, std::size_t, node*
        xmm0–xmm15	    16 B	SIMD, also float/double	        __m128i
        ymm0–ymm15	    32 B	bigger SIMD (AVX)	            __m256i
        zmm0–zmm31	    64 B	biggest SIMD (AVX-512)	        __m512i
    - CPU has an instruction that is used to write data to WCB, which is movntdq.
    - to use that instruction, we need to use a function: _mm_stream_si128(...), which is an intrinsic.
        - intrinsic:
            - a function provided by the compiler rather than an external library.
            - map 1-to-1 to a specific hardware assembly instruction.
            - --> _mm_stream_si128() is a wrapper for movntdq instruction.
    - _mm_stream_si128(where, what): 
        - take these 16 bytes and deliver them to this address, without passing through the cache.
        - this function is the one that takes the most data and write them that can work on every x86-64 CPU without extra flags.
    - a struct is like a big box, with smaller boxes inside, with each smaller box represents 1 field, and each box has an address.
        - --> we can access each field using address.
    - our struct in bw_probe is 64 bytes in size, but its only field is 8 bytes, and that only box stands at the beginning of the struct.
        - --> we can modify that field using address.
    - const __m128i value = _mm_set1_epi32(1):
        - make a 16-byte SIMD vector containing 4 copies of integer 1, which is 32 bits.
        - SIMD vector lives in the xmm CPU register.
    - __m128i* slot = reinterpret_cast<__m128i*>(&buffer[i]):
        - re-cast the address of the object inside buffer.
    - _mm_sfence():
        - an intrinsic mapped to SFENCE instruction:
            - normal (cache) stores: ensure all store instructions before _mm_sfence() visible to other cores before any store after it. 
            - NT stores: ensure all the NT store instructions before _mm_sfence() are pushed out of the core's WCBs.
        - only work with store instructions.
- probe_stability.cpp:
    - check whether the probe is stable or not.
    - it runs the probe 100 times on a quiet machine.
    - if the result from the probe changes each time --> the probe is not stable --> the probe can not be trusted.
- analyze bw_probe_stability.png:
    - we can see that in the most stable case, tuned (in which the we turn off any features we know that can cause the cores to run unstably, and also make the shared parts between cores run at maximum performance), the result of gap=none (running with no 100ms break) is fairly stable --> the probe returns correct result --> the probe is trustworthy.
    - but in case where we need to wait for 100ms between calls, the results jump wildly between calls:
        - after testing, we found out that the memory will stay active for ~5ms after the probe done running, but we will wait for 100ms --> that means next time the probe will still run with few bandwidth.
        - but we can see in the graph that the bandwidth got big sometimes --> it can be due to program(s) that keep the memory active at that time.
        - but whatever the reason is, we now know that the unstability actually comes from the unpredictability of the memory's speed.
    - solution for unstability:
        - after the official run, we wait for 98ms.
        - then we will run a warmup run for 2ms.
        - then we will run the official run again + time it.
        - --> put the warmup for 2ms inside measure_bandwidth before the actual burst_helper().
    - after adding the warmup before each actual run, the results become really stable between calls now.
    - --> the probe run stably throughout all the conditions.
- Virtual memory, TLB, and huge pages.
    - memory paging (p1):
        - virtual memory gives each process an impression that it fully controls a contiguous region of memory -- in reality that virtual address space is mapped to multiple smaller blocks of physical memory called pages.
        - pages can be both in RAM or disk.
        - page's size is typically 4KB, but it can be varied.
        ![alt text](image/virtual_memory.png)
        - page table:
            - a data structure stored in RAM.
            - each process has a page table.
            - process works with virtual memory address, then memory system translate that virtual address to physical address on RAM by searching up TLB or that process's page table.
        - TLB (translation lookaside buffer) = a special hardware cache storing recent address translation.
    - memory paging (p2):
        - analyze the snippet:
            ```
                const int N = (1 << 13);   // 8,192 loop iterations
                int a[D * N];
                for (int i = 0; i < D * N; i += D)
                    a[i] += 1;
            ```
            - no matter what how big D is, the number of iterations (N) stays the same.
            - size of an int is 4 bytes, and size of a cache line is 64 bytes.
                --> a cache line can store 16 ints.
            - if a stride (D) >= 16 --> we access ints that are at least 16 ints away --> they are in different cache lines.
            - the number of iterations is N, and for each iteraion, we pull one cache line.
                --> the total memory we pull to cache = 64 * N = 64 * 2^13 = 2^19 --> fit to L2 cache.
            - if the benchmark code above runs repeatedly:
                - when D is huge --> we need to access a lot more different pages.
                - the size of TLB is limited.
                --> if the TLB can hold 8 MB of pages, but we need to access 16 MB of pages repeatedly
                --> a lot TLB misses.
                --> reduce performance.
            - if the benchmark code above runs once:
                - when D is small --> we access more ints in a page.
                    --> first access will trigger TLB miss.
                    --> the rest of the accesses to that page will have better performance.
                - when D is big --> we access ints across different pages.
                    --> almost 1 access = 1 TLB miss.
                    --> bad performance.
        - changing page size:
            - we can increase the page size to reduce the pressure on the TLB capacity.
            - it does help increase the performance:
            ![alt text](image/big_page_size.png)
            --> use bigger page size is good when we have any sort of sparse reads.
        - THP (Transparent Huge Pages) = Linux automatically giving you 2 MB pages behind the scenes instead of 4 KB pages.
        - madvise (the OS mode) = "Opt-in only"—no huge pages unless your code asks.
        - MADV_HUGEPAGE (the code flag) = Your C++ code actually asking for huge pages on one specific array or buffer.
    - the only thing that bigger page size can help reduce: time spending on address translation.
        - bigger page size does not make cache, RAM, or bandwidth faster.
        --> super helpful when the program touches many different pages.
        --> if the time on access pages is dominated by other time (e.g. time waiting for RAM) --> bigger page size is not that helpful.
        --> huge page is helpful when TLB misses are big part of the time.
    - for this step, we want to measure avg latency with each array size with 4KB and 2MB page sizes to see does bigger page size helps.
    - prefetcher can only fetch data from pages that already have translation in TLB.
        --> so when almost every cache line access is on a new page, the prefetcher helps very little.
        - every new access on a new page will need a new translation in TLB.
    - for this task, our goal is to measure the effect of big page size as well as how does each page size affects the avg element access latency.
        - we need to check huge pages are available in linux config.
            - cat /sys/kernel/mm/transparent_hugepage/enabled
            - always or madvise is ok.
        - then, we need to create a buffer with different page size (4KB vs 2MB).
            - in case of 2MB, we will require the OS to back our buffer with 2MB pages --> need to reserve pages in the OS first.
            - then we use mmap to allocate memory for our program:
                - both program needs plain and private (not shared with any other program) memory.
                - to make the buffer backed by 2MB paif we use madvise, then we still have a chance to receive 2MB, so if we use never, then our buffer will be backed by 4kb only? if thats the case, then we will ges only, use flag "MAP_HUGETLB".
                - to make the buffer backed by 4KB pages only, use madvise(..., MADV_NOHUGEPAGE) --> forcing the buffer to use 4KB pages.
        - cat /proc/self/smaps_rollup -- check how much of the current program's memory is stored in 2MB pages.
            - AnonHugePages: 
                - how much of the program's memory is automatic 2MB pages.
                - we get that when we use madvise(MADV_HUGEPAGE) or the system setting is "always".
            - Private_Hugetlb:
                - how much of the program's memory is reserved 2MB pages.
                - we get that when asking mmap(... MAP_HUGETLB).
            Mode	Change in AnonHugePages	                            Change in Private_Hugetlb
            small	0 (MADV_NOHUGEPAGE forbids them)	                            0
            huge	0 (MAP_HUGETLB doesn't use the automatic system)	        ≈ buffer size
        - we also need TLB counters:
            - walk_completed = how often the CPU had to walk the page table.
            - walk_active = how long those walks took, in cycles.
        - each core of a CPU has multiple TLBs:
            TLB	                    Holds	                Slots
            L1 dTLB, part A	    4 KB pages only	            128
            L1 dTLB, part B	    2 MB pages only	            32
            L2 STLB	            4 KB or 2 MB pages	        up to 2048 for 4KB, 1024 for 2MB
            --> if we find a 2MB-page translation, CPU will check L1 dTLB part B first, then L2 STLB, then if still can not find the translation, then it will find it in the page table.
        - P cores and E cores have different TLBs.  
        - like usual, we will run this task on a p-core.
        - for striding:
            - we want to see the affect of big page size --> we want to have more TLB misses with small page size.
            --> we should access more pages than the reach of the TLB.
            - we choose the number of accesses such that:
                - 4 KB pages: misses are expected.
                - 2 MB pages: no misses.
            --> clearly show the improvement of using big page size.
        - we use perf_counting(on/off) to count perf stat for the chase only.
            - perf stat gives us counts of hardware events.
            Event	                        Counts	                                            Tells us
            cycles	                        CPU clock cycles	                                total time, in cycles
            dtlb_load_misses.stlb_hit	    loads that missed the L1 dTLB but hit the STLB	    cheap misses
            dtlb_load_misses.walk_completed	loads that missed both TLBs and did a page walk	    expensive misses
            dtlb_load_misses.walk_active	cycles during which a page walk was running	        time lost to page walks
    - analyze tlb.png:
        - for striding, we can see that using big page really improves the performance.
            - big page --> less time spending on waiting for TLB misses --> can do more increments per second.
        - for random pointer chase, we can see that using big page does help improve the latency, but waiting for cache misses dominates the latency gap.
        --> in general, using big pages does help improving the performance.
        --> TLB misses is also a problem to consider for neighbour contention:
            - Each core has its own TLB, so a neighbour can't remove our entries.
            - But page tables are also stored in the shared L3. A neighbour that fills L3 pushes them out, so our page walks get slower.
            - 4 KB pages: many page walks, all slowed down. 2 MB pages: almost no page walks.
            (but if a neighbour runs on our core --> it can remove our TLB entries --> also raise runtime --> another sign of contention).
- NUMA:
    - non-uniform memory architecture.
    - also used in big machines.
    - in the simplest form of NUMA, a processor can have local memory --> cheaper to access than accessing memory local to other processors.
    - diff NUMA architectures:
        - starting problem:
            - as we may know, all cores need to go through a shared memory controller to get to RAM.
            - cons: cause the bottlneck when more cores using that.
        - direct interconnects:
            - each core has its own directly attached RAM.
            - each core connects to its neighbouring CPUs by a fast point-to-point link.
            --> if a core needs data on another core's RAM, it needs to make a request over the link.
            - cons: we want the topology to be as small as possible --> less direct links --> more latency between distant cores.
        - shared memory across seperate boxes (large-scale NUMA):
            - multiple server boxes wired together using a high-speed interconnect --> those boxes can boot one OS and share one global memory address space --> act like a giant computer.
            - if a cpu on node A reads a memory address that physically lives in node B's RAM -- the interconnect controller on node A requests data from node B's interconnect controller without network socket or MPI.
            - cons: expensive hardware + interconnect can get congested under heavy traffic.
    - OS support for NUMA:
        - without striping: pages for a program got allocated on a core's local memory, and when that program got migrated to another core --> memory now is remote.
        - with striping (interleaving): OS spreads a program's memory pages evenly across all NUMA nodes --> when a program got migrated due to load balancing, latency penalty is not too painful.
    - socket:
        - not network socket -- network socket is a software endpoint (IP + port) used for TCP/UDP communication.
        - CPU socket:
            - a slot on the motherboard to put CPU chip in.
            - ![alt text](image/cpu_socket.png)
            - 2-socket machine = a server that has 2 physical processor chips installed on the same motherboard, and each has its directly attached RAM --> 2-node NUMA system.
        - multi-socket machine (classic NUMA): 
            - two or more physical CPU chips on the same motherboard -- each has its own RAM.
            - use a fast interconnect link between CPU chips to cross data from RAM of socket 0 to socket 1's RAM.
        - single-socket machine, multi-NUMA:
            - for massive server chip:
                - multiple cores inside (e.g. 64, 128, ...).
                - those are divided into clusters (1 cluster = 1 NUMA node = 1 group of cores).
                - each cluster has its own memory controller to access a portion of shared RAM.
            - for normal laptop chip:
                - 1 cluster.
                - 1 memory controller --> equal latency to RAM.
                --> normal laptop does not have NUMA, it has UMA instead.