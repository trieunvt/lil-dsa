#include <iostream>
#include <stdexcept>
#include <string>

#include "encoder.h"

void usage() {
    std::cout << "Usage: av1_encoder <input_file.y4m> <output_file.webm> [quant_step]\n";
}

int main(int argc, char** argv) {
    try {
        if (argc < 3 || argc > 5) {
            usage();
            return 1;
        }

        const int quant_step = (argc >= 4) ? std::stoi(argv[3]) : 8;
        encoder::encode(argv[1], argv[2], quant_step);
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << "\n";
        return 2;
    }
}
