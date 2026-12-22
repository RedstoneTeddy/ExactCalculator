#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

// A small PNG writer, so a graph can be saved as a picture without another library.
// It compresses with LZ77 and the fixed Huffman codes of deflate: much smaller than raw pixels for a graph with
// large areas of one color, and every PNG reader can read it.

namespace util {

    // "rgb": 3 bytes per pixel, the rows from top to bottom, width * height * 3 bytes.
    // Throws std::runtime_error for a wrong size or 0 pixels. Returns the bytes of the file.
    std::string Encode_png(int width, int height, std::span<const std::uint8_t> rgb);
    // Encode_png, then Write_file
    void Write_png(const std::filesystem::path& file_path, int width, int height, std::span<const std::uint8_t> rgb);
}
