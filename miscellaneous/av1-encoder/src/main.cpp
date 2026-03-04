#include <iostream>
#include <stdexcept>
#include <string>

#include "encoder.h"

void usage() {
    std::cout << "Usage: av1_encoder <input_file.y4m> <output_file.webm> [quant_step] [profile]\n";
    std::cout << "  Profiles: fast | balanced | quality (default: balanced)\n";
}

int main(int argc, char** argv) {
    try {
        if (argc < 3 || argc > 5) {
            usage();
            return 1;
        }

        const int quant_step = (argc >= 4) ? std::stoi(argv[3]) : 8;
        const std::string profile = (argc >= 5) ? argv[4] : "balanced";
        encoder::encode(argv[1], argv[2], quant_step, profile);
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << "\n";
        return 2;
    }
}
