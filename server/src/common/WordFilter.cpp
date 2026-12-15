#include "WordFilter.h"

#include <fstream>
#include <memory>
#include <queue>
#include <stdexcept>

namespace {
std::unique_ptr<const api::WordFilter> filter;
unsigned char folded(unsigned char byte) {
    return byte >= 'A' && byte <= 'Z' ? byte + ('a' - 'A') : byte;
}
}

api::WordFilter::WordFilter(const std::filesystem::path &path) {
    if (std::filesystem::file_size(path) > 1024 * 1024)
        throw std::runtime_error("Anonymous moderation dictionary is too large");
    std::ifstream file(path);
    if (!file) throw std::runtime_error("Cannot open anonymous moderation dictionary");
    std::string line;
    bool first = true;
    while (std::getline(file, line)) {
        if (first && line.starts_with("\xef\xbb\xbf")) line.erase(0, 3);
        first = false;
        const auto begin = line.find_first_not_of(" \t\r");
        if (begin == line.npos || line[begin] == '#') continue;
        const auto end = line.find_last_not_of(" \t\r");
        const auto pattern = std::string_view(line).substr(begin, end - begin + 1);
        std::size_t state = 0;
        for (const unsigned char byte : pattern) {
            const auto [edge, inserted] = nodes_[state].edges.try_emplace(folded(byte), nodes_.size());
            state = edge->second;
            if (inserted) nodes_.emplace_back();
        }
        nodes_[state].terminal = true;
    }
    if (file.bad()) throw std::runtime_error("Cannot read anonymous moderation dictionary");

    std::queue<std::size_t> pending;
    for (const auto &[byte, child] : nodes_.front().edges) pending.push(child);
    while (!pending.empty()) {
        const auto parent = pending.front();
        pending.pop();
        for (const auto &[byte, child] : nodes_[parent].edges) {
            auto &node = nodes_[child];
            node.failure = next(nodes_[parent].failure, byte);
            node.terminal |= nodes_[node.failure].terminal;
            pending.push(child);
        }
    }
}

std::size_t api::WordFilter::next(std::size_t state, unsigned char byte) const {
    for (;;) {
        const auto edge = nodes_[state].edges.find(byte);
        if (edge != nodes_[state].edges.end()) return edge->second;
        if (state == 0) return 0;
        state = nodes_[state].failure;
    }
}

bool api::WordFilter::matches(std::string_view text) const {
    std::size_t state = 0;
    for (const unsigned char byte : text) {
        state = next(state, folded(byte));
        if (nodes_[state].terminal) return true;
    }
    return false;
}

void api::initializeWordFilter(const std::filesystem::path &path) {
    filter = std::make_unique<const WordFilter>(path);
}

bool api::matchesAnonymousWord(std::string_view text) { return filter->matches(text); }
