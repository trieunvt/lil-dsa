#pragma once

#include <string>

namespace encoder {

void encode(const std::string& input_file,
			const std::string& output_file,
			int quant_step,
			const std::string& profile = "balanced");

} // namespace encoder
