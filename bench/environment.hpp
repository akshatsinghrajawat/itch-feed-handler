#pragma once

#include <sched.h>
#include <sys/utsname.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>

// The block that goes on top of every results file. Anything the machine won't say is "unknown".
namespace bench {

inline std::string first_line(const std::string& path) {
    std::ifstream in(path);
    std::string line;
    if (!std::getline(in, line)) return "unknown";
    return line;
}

// the value after the colon on the first line that starts with `key`
inline std::string field(const std::string& path, const std::string& key) {
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        if (!line.starts_with(key)) continue;
        const std::size_t colon = line.find(':');
        const std::size_t from = line.find_first_not_of(" \t", colon + 1);
        if (colon != std::string::npos && from != std::string::npos) return line.substr(from);
    }
    return "unknown";
}

inline std::string file_hash(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return "unknown";
    std::uint64_t h = 0xCBF29CE484222325ull;
    for (char c; in.get(c);) h = (h ^ static_cast<unsigned char>(c)) * 0x100000001B3ull;
    char text[17];
    std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(h));
    return text;
}

inline bool pin(int core) noexcept {
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(static_cast<std::size_t>(core), &set);
    return sched_setaffinity(0, sizeof set, &set) == 0;
}

inline std::string cpu_khz(int core) {
    return first_line("/sys/devices/system/cpu/cpu" + std::to_string(core) +
                      "/cpufreq/scaling_cur_freq");
}

inline std::string environment(int core) {
    const std::string cpu = "/sys/devices/system/cpu/cpu" + std::to_string(core) + "/cpufreq/";
    utsname names{};
    const bool named = uname(&names) == 0;
    std::string out;
    out += "cpu: " + field("/proc/cpuinfo", "model name") + '\n';
    out += "pinned_core: " + std::to_string(core) + '\n';
    out += "governor: " + first_line(cpu + "scaling_governor") + '\n';
    out += "intel_no_turbo: " + first_line("/sys/devices/system/cpu/intel_pstate/no_turbo") + '\n';
    out += "ram: " + field("/proc/meminfo", "MemTotal") + '\n';
    out += std::string("kernel: ") + (named ? names.release : "unknown") + '\n';
    out += std::string("compiler: ") + __VERSION__ + '\n';
    out += std::string("flags: ") + ITCH_BENCH_FLAGS + '\n';
    out += "binary_fnv1a: " + file_hash("/proc/self/exe") + '\n';
    return out;
}

}  // namespace bench
