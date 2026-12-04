#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <sys/stat.h>

namespace fs = std::filesystem;

struct FileInfo {
    fs::path path;
    struct stat status;
};

std::ifstream open_file(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("cannot open " + path.string());
    }
    input.exceptions(std::ios::badbit);
    return input;
}

std::uint64_t hash_file(const fs::path& path) {
    auto input = open_file(path);
    std::uint64_t hash = 14695981039346656037ULL;
    std::array<char, 65536> buffer;

    while (input) {
        input.read(buffer.data(), buffer.size());
        for (std::streamsize i = 0; i < input.gcount(); ++i) {
            hash ^= static_cast<unsigned char>(buffer[i]);
            hash *= 1099511628211ULL;
        }
    }

    return hash;
}

bool equal_contents(const fs::path& first, const fs::path& second) {
    auto left = open_file(first);
    auto right = open_file(second);
    std::array<char, 65536> a;
    std::array<char, 65536> b;

    while (left && right) {
        left.read(a.data(), a.size());
        right.read(b.data(), b.size());
        if (left.gcount() != right.gcount() ||
            !std::equal(a.begin(), a.begin() + left.gcount(), b.begin())) {
            return false;
        }
    }

    return left.eof() && right.eof();
}

FileInfo inspect_file(const fs::path& path) {
    struct stat status {};
    if (::lstat(path.c_str(), &status) != 0) {
        throw std::system_error(errno, std::generic_category(), path.string());
    }
    if (!S_ISREG(status.st_mode)) {
        throw std::runtime_error("not a regular file: " + path.string());
    }
    return {path, status};
}

void replace_with_link(const fs::path& original, const fs::path& duplicate) {
    std::string pattern = (duplicate.parent_path() / ".lab3-XXXXXX").string();
    const char* directory = ::mkdtemp(pattern.data());
    if (directory == nullptr) {
        throw std::system_error(errno, std::generic_category(), pattern);
    }

    const fs::path temporary_directory = directory;
    const fs::path temporary_link = temporary_directory / "link";
    std::error_code operation_error;
    fs::create_hard_link(original, temporary_link, operation_error);
    if (!operation_error) {
        fs::rename(temporary_link, duplicate, operation_error);
    }

    std::error_code cleanup_error;
    fs::remove(temporary_link, cleanup_error);
    if (!cleanup_error) {
        fs::remove(temporary_directory, cleanup_error);
    }
    if (operation_error) {
        throw std::system_error(operation_error, "cannot replace " + duplicate.string());
    }
    if (cleanup_error) {
        throw std::system_error(cleanup_error, "cannot clean " + temporary_directory.string());
    }
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: " << argv[0] << " DIRECTORY\n";
        return 2;
    }

    try {
        const fs::path root = argv[1];
        if (!fs::is_directory(root)) {
            std::cerr << "Not a directory: " << root << '\n';
            return 2;
        }

        std::vector<fs::path> paths;
        for (const auto& entry : fs::recursive_directory_iterator(root)) {
            if (fs::is_regular_file(entry.symlink_status())) {
                paths.push_back(entry.path());
            }
        }
        std::sort(paths.begin(), paths.end());

        std::map<std::pair<dev_t, std::uint64_t>, std::vector<FileInfo>> groups;
        std::size_t replacements = 0;
        bool had_errors = false;

        for (const auto& path : paths) {
            try {
                const auto file = inspect_file(path);
                auto& candidates = groups[{file.status.st_dev, hash_file(path)}];
                const auto match = std::find_if(candidates.begin(), candidates.end(),
                    [&file](const FileInfo& candidate) {
                        return candidate.status.st_ino == file.status.st_ino ||
                            (candidate.status.st_size == file.status.st_size &&
                             equal_contents(candidate.path, file.path));
                    });

                if (match == candidates.end()) {
                    candidates.push_back(file);
                } else if (match->status.st_ino != file.status.st_ino) {
                    replace_with_link(match->path, file.path);
                    ++replacements;
                    std::cout << file.path << " -> " << match->path << '\n';
                }
            } catch (const std::exception& error) {
                std::cerr << "Error: " << error.what() << '\n';
                had_errors = true;
            }
        }

        std::cout << "Files scanned: " << paths.size() << '\n'
                  << "Files replaced: " << replacements << '\n';
        return had_errors ? 1 : 0;
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
}