#pragma once

#include <filesystem>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace api {
class WordFilter {
public:
    explicit WordFilter(const std::filesystem::path &path);
    bool matches(std::string_view text) const;

private:
    struct Node {
        std::unordered_map<unsigned char, std::size_t> edges;
        std::size_t failure = 0;
        bool terminal = false;
    };
    std::vector<Node> nodes_{1};
    std::size_t next(std::size_t state, unsigned char byte) const;
};

void initializeWordFilter(const std::filesystem::path &path);
bool matchesAnonymousWord(std::string_view text);
}
