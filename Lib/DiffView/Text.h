#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace diffview
{
// A trailing newline makes no empty last line; "" is {}.
std::vector<std::string> splitLines(std::string_view text);

// `git ... -z` output.
std::vector<std::string> splitNul(std::string_view text);

std::string trim(std::string_view text);

// Drops `ESC [ ... letter` sequences, the way git and grep colour their output.
std::string removeTerminalColourCodes(std::string_view text);

// Control bytes become '?' so file content can never drive the terminal.
std::string displayable(std::string_view line, int tabWidth = 4);

int codepointCount(std::string_view text);

// Never empty: "" wraps to {""}.
std::vector<std::string> wrap(std::string_view line, int width);

// The last `count` code points, all of the text when it has fewer.
std::string_view keepLastCodepoints(std::string_view text, int count);

// The path's end, which names the file, when the whole path does not fit.
std::string fitPathToWidth(const std::string& path, int width);

struct ByteRange
{
    std::size_t start = 0;
    std::size_t length = 0;
};

// Like wrap, but the pieces keep every byte, the breaking space included, so
// byte offsets into the line (tokens, changed spans) still apply to them.
std::vector<ByteRange> findWrapRanges(std::string_view line, int width);

// Stable across runs and platforms, unlike std::hash.
std::uint64_t fnv1a(std::string_view text,
                    std::uint64_t seed = 14695981039346656037ull);
} // namespace diffview
