#pragma once
#include "../core/formats.hpp"
#include <string>
namespace cml { bool is(std::vector<uint8_t> const& d); formats::Macro read(std::vector<uint8_t> const& d); }
