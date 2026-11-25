//
// Created by willbz on 9/2/26.
//
#include "flit/core/services/ExecutablePath.h"

#if defined(_WIN32)
    #define WIN32_LEAN_AND_MEAN
    #include <Windows.h>
#elif defined(__APPLE__)
    #include <mach-o/dyld.h>
#elif defined(__linux__)
    #include <cerrno>
    #include <vector>
    #include <unistd.h>
#else
    #error "GetExecutablePath is not implemented for this platform"
#endif

namespace {

// NOTE: The code for Windows has not been tested and may not work
#if defined(_WIN32)

    std::filesystem::path GetPlatformExecutablePath() {
        std:vector<wchar_t> buffer(256);

        while (true) {
            SetLastError(ERROR_SUCCESS);

            const DWORD length = GetModuleFileNameW(
                nullptr,
                buffer.data(),
                static_cast<DWORD>(buffer.size())
            );

            if (length == 0) {
                throw std::system_error(
                    static_cast<int>(GetLastError()),
                    std::system_category(),
                    "GetModuleFileNameW failed"
                );
            }

            if (length < buffer.size() - 1) {
                return std::filesystem::path(
                    buffer.data(),
                    buffer.data() + length
                );
            }

            buffer.resize(buffer.size() * 2);
        }
    }

#elif defined(__APPLE__)

    std::filesystem::path GetPlatformExecutablePath() {
        std::uint32_t requiredSize = 0;
        _NSGetExecutablePath(nullptr, &requiredSize);

        if (requiredSize == 0) {
            throw std::runtime_error(
                "_NSGetExecutablePath did not return a required size"
            );
        }

        std::vector<char> buffer(requiredSize);

        if (_NSGetExecutablePath(buffer.data(), &requiredSize) != 0) {
            throw std::runtime_error(
                "_NSGetExecutablePath failed"
            );
        }

        std::error_code error;
        const auto canonicalPath = std::filesystem::canonical(
            std::filesystem::path(buffer.data()),
            error
        );

        if (error) {
            throw std::system_error(
                error,
                "Could not canonicalize the executable path"
            );
        }

        return canonicalPath;
    }

#elif defined(__linux__)

    std::filesystem::path GetPlatformExecutablePath() {
        std::vector<char> buffer(256);

        while (true) {
            const ssize_t length = readlink(
                "/proc/self/exe",
                buffer.data(),
                buffer.size()
            );

            if (length < 0) {
                throw std::system_error(
                    errno,
                    std::generic_category(),
                    "Could not read /proc/self/exe"
                );
            }

            if (static_cast<std::size_t>(length) < buffer.size()) {
                return {
                    buffer.data(),
                    buffer.data() + length
                };
            }

            buffer.resize(buffer.size() * 2);
        }
    }

#endif

}

namespace Flit {

    std::filesystem::path GetExecutablePath() {
        return GetPlatformExecutablePath().lexically_normal();
    }

    std::filesystem::path GetExecutableDirectory() {
        const auto executablePath = GetExecutablePath();
        const auto directory = executablePath.parent_path();

        if (directory.empty()) {
            throw std::runtime_error(
                "The executable path does not have a parent directory"
            );
        }

        return directory;
    }

}
