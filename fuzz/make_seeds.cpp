// Writes the golden fixtures as BinaryFILE buffers: one file each, and one with all of them.

#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <string>

#include "fixtures.hpp"

namespace {

void write_frame(std::FILE* file, const Bytes& m) {
    CHECK(std::fputc(static_cast<int>(m.size() >> 8), file) != EOF);
    CHECK(std::fputc(static_cast<int>(m.size() & 0xFF), file) != EOF);
    CHECK(std::fwrite(m.data(), 1, m.size(), file) == m.size());
}

std::FILE* open(const std::filesystem::path& path) {
    std::FILE* file = std::fopen(path.c_str(), "wb");
    CHECK(file != nullptr);
    return file;
}

}  // namespace

int main(int argc, char** argv) {
    CHECK(argc == 2);
    const std::filesystem::path directory = argv[1];
    std::filesystem::create_directories(directory);

    std::FILE* every = open(directory / "all");
    for (const Bytes* fixture : golden::all) {
        const char type = static_cast<char>(fixture->front());
        // upper and lower case types must not collide on a case insensitive disk
        std::FILE* one = open(directory / ("type-" + std::to_string(int{type})));
        write_frame(one, *fixture);
        write_frame(every, *fixture);
        CHECK(std::fclose(one) == 0);
    }
    CHECK(std::fclose(every) == 0);
}
