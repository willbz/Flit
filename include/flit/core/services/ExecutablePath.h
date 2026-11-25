//
// Created by willbz on 9/2/26.
//
#pragma once

#include <filesystem>

namespace Flit {

    [[nodiscard]] std::filesystem::path GetExecutablePath();

    [[nodiscard]] std::filesystem::path GetExecutableDirectory();

}
