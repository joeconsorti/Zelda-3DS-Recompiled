// SPDX-License-Identifier: GPL-2.0-or-later
#include "module.hpp"
using namespace saria;

int main(int argc, char** argv) try {
    static_assert(std::endian::native==std::endian::little);
    if (argc!=2) throw std::runtime_error("expected text byte count");
    const auto size=std::stoul(argv[1]);
    if (!size || size%4 || size>0x900000) throw std::runtime_error("invalid input length");
    std::vector<U> input(size/4);
    std::ifstream text("text.bin",std::ios::binary);
    if (!text.read(reinterpret_cast<char*>(input.data()),size) || text.peek()!=EOF)
        throw std::runtime_error("short or oversized text");
    U literals{},linked{};
    auto code=buildModule(input,literals,linked);
    auto write=[](const char* path,const auto& words) {
        std::ofstream f(path,std::ios::binary);
        f.write(reinterpret_cast<const char*>(words.data()),words.size()*sizeof(U));
        f.close();
        if (!f) throw std::runtime_error("failed to write native module");
    };
    write("arm64.bin",code.words);
    write("entries.bin",code.offsets);
    std::cout<<"{\"input_words\":"<<input.size()<<",\"translated_slots\":"<<code.count
             <<",\"non_entries\":"<<input.size()-code.count<<",\"direct_transfers\":"<<linked
             <<",\"direct_literals\":"<<literals<<",\"native_bytes\":"<<code.words.size()*4<<"}\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
