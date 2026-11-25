// Test-only driver. The actual v1.1.4 C++ lexer implementation is extracted
// at test time from src/parsing/parsers.cpp (not copied into this file).
#include "parsers.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

int main(int argc, char** argv) {
    if(argc != 2) {
        std::cerr << "Usage: alice-reference-lexer <script-file>\n";
        return 2;
    }
    std::ifstream file(argv[1], std::ios::binary);
    if(!file) {
        std::cerr << "Cannot read script: " << argv[1] << "\n";
        return 1;
    }
    const std::string input(std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{});
    parsers::token_generator generator(input.data(), input.data() + input.size());
    for(;;) {
        auto token = generator.get();
        if(token.type == parsers::token_type::unknown)
            break;
        const auto start = std::size_t(token.content.data() - input.data());
        std::cout << static_cast<unsigned>(token.type) << '\t' << token.line
                  << '\t' << start << '\t' << token.content.size() << '\n';
    }
}
