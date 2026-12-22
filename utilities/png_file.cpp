#include "png_file.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <stdexcept>
#include <vector>

#include "file_handler.hpp"

// "Library-private" functions
namespace {
    constexpr int MIN_MATCH = 3;
    constexpr int MAX_MATCH = 258;
    constexpr int WINDOW = 32768;
    constexpr int MAX_CHAIN = 48;     // How many older places are tried for a match: more is slower and a bit smaller
    constexpr int HASH_BITS = 15;

    constexpr std::array<int, 29> LENGTH_BASE = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                                 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    constexpr std::array<int, 29> LENGTH_EXTRA = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                                                  3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    constexpr std::array<int, 30> DISTANCE_BASE = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385,
                                                   513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    constexpr std::array<int, 30> DISTANCE_EXTRA = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7,
                                                    8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

    // Deflate writes bits from the lowest one up; Huffman codes go from their highest bit down
    class Bit_writer {
    public:
        std::string bytes;

        void Bits(std::uint32_t value, int count) {
            for (int i = 0; i < count; i++) {
                this->Bit((value >> i) & 1u);
            }
        }

        void Code(std::uint32_t code, int length) {
            for (int i = length - 1; i >= 0; i--) {
                this->Bit((code >> i) & 1u);
            }
        }

        void Finish() {
            if (this->used > 0) {
                this->bytes.push_back(static_cast<char>(this->current));
                this->current = 0;
                this->used = 0;
            }
        }

    private:
        std::uint32_t current = 0;
        int used = 0;

        void Bit(std::uint32_t bit) {
            this->current |= bit << this->used;
            if (++this->used == 8) {
                this->Finish();
            }
        }
    };

    // The fixed Huffman code of a literal (0-255), the end (256) or a length code (257-285)
    void Write_symbol(Bit_writer& writer, int symbol) {
        if (symbol < 144) {
            writer.Code(static_cast<std::uint32_t>(0x30 + symbol), 8);
        } else if (symbol < 256) {
            writer.Code(static_cast<std::uint32_t>(0x190 + symbol - 144), 9);
        } else if (symbol < 280) {
            writer.Code(static_cast<std::uint32_t>(symbol - 256), 7);
        } else {
            writer.Code(static_cast<std::uint32_t>(0xC0 + symbol - 280), 8);
        }
    }

    void Write_match(Bit_writer& writer, int length, int distance) {
        int code = 0;
        while (code + 1 < static_cast<int>(LENGTH_BASE.size()) && LENGTH_BASE[code + 1] <= length) {
            code++;
        }
        Write_symbol(writer, 257 + code);
        writer.Bits(static_cast<std::uint32_t>(length - LENGTH_BASE[code]), LENGTH_EXTRA[code]);
        int distance_code = 0;
        while (distance_code + 1 < static_cast<int>(DISTANCE_BASE.size()) && DISTANCE_BASE[distance_code + 1] <= distance) {
            distance_code++;
        }
        writer.Code(static_cast<std::uint32_t>(distance_code), 5);
        writer.Bits(static_cast<std::uint32_t>(distance - DISTANCE_BASE[distance_code]), DISTANCE_EXTRA[distance_code]);
    }

    // One deflate block with the fixed codes, LZ77 with a hash chain
    std::string Deflate(const std::vector<std::uint8_t>& data) {
        Bit_writer writer;
        writer.Bits(1, 1); // The last block
        writer.Bits(1, 2); // Fixed Huffman codes
        const int size = static_cast<int>(data.size());
        std::vector<int> head(1 << HASH_BITS, -1);
        std::vector<int> previous(static_cast<std::size_t>(size), -1);
        const auto hash = [&](int at) {
            const std::uint32_t value = (static_cast<std::uint32_t>(data[at]) << 16) | (static_cast<std::uint32_t>(data[at + 1]) << 8) | data[at + 2];
            return static_cast<int>((value * 2654435761u) >> (32 - HASH_BITS));
        };
        const auto insert = [&](int at) {
            if (at + MIN_MATCH <= size) {
                const int key = hash(at);
                previous[at] = head[key];
                head[key] = at;
            }
        };
        int at = 0;
        while (at < size) {
            int best_length = 0;
            int best_distance = 0;
            if (at + MIN_MATCH <= size) {
                int candidate = head[hash(at)];
                const int limit = std::min(MAX_MATCH, size - at);
                for (int tries = 0; candidate >= 0 && at - candidate <= WINDOW && tries < MAX_CHAIN; tries++) {
                    int length = 0;
                    while (length < limit && data[candidate + length] == data[at + length]) {
                        length++;
                    }
                    if (length > best_length) {
                        best_length = length;
                        best_distance = at - candidate;
                        if (length == limit) {
                            break;
                        }
                    }
                    candidate = previous[candidate];
                }
            }
            if (best_length >= MIN_MATCH) {
                Write_match(writer, best_length, best_distance);
                for (int i = 0; i < best_length; i++) {
                    insert(at + i);
                }
                at += best_length;
            } else {
                Write_symbol(writer, data[at]);
                insert(at);
                at++;
            }
        }
        Write_symbol(writer, 256);
        writer.Finish();
        return writer.bytes;
    }

    std::uint32_t Crc32(const std::string& bytes) {
        static const std::array<std::uint32_t, 256> table = [] {
            std::array<std::uint32_t, 256> values{};
            for (std::uint32_t n = 0; n < 256; n++) {
                std::uint32_t c = n;
                for (int k = 0; k < 8; k++) {
                    c = (c & 1u) != 0 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                }
                values[n] = c;
            }
            return values;
        }();
        std::uint32_t crc = 0xFFFFFFFFu;
        for (const char byte : bytes) {
            crc = table[(crc ^ static_cast<std::uint8_t>(byte)) & 0xFFu] ^ (crc >> 8);
        }
        return crc ^ 0xFFFFFFFFu;
    }

    std::uint32_t Adler32(const std::vector<std::uint8_t>& data) {
        std::uint32_t a = 1;
        std::uint32_t b = 0;
        for (const std::uint8_t byte : data) {
            a = (a + byte) % 65521u;
            b = (b + a) % 65521u;
        }
        return (b << 16) | a;
    }

    void Add_uint32(std::string& bytes, std::uint32_t value) {
        for (int shift = 24; shift >= 0; shift -= 8) {
            bytes.push_back(static_cast<char>((value >> shift) & 0xFFu));
        }
    }

    void Add_chunk(std::string& file, const char* type, const std::string& data) {
        Add_uint32(file, static_cast<std::uint32_t>(data.size()));
        const std::string typed = std::string(type) + data;
        file += typed;
        Add_uint32(file, Crc32(typed));
    }

    int Filter_cost(const std::vector<std::uint8_t>& row) {
        int cost = 0;
        for (const std::uint8_t byte : row) {
            cost += byte < 128 ? byte : 256 - byte; // Small numbers (near 0 both ways) compress best
        }
        return cost;
    }

    // Every row gets the filter that makes its bytes smallest: none, "Sub" (minus the pixel left) or "Up" (minus
    // the pixel above). One color areas become zeros, which compress very well.
    std::vector<std::uint8_t> Filter_rows(int width, int height, std::span<const std::uint8_t> rgb) {
        const std::size_t row_size = static_cast<std::size_t>(width) * 3;
        std::vector<std::uint8_t> filtered;
        filtered.reserve((row_size + 1) * static_cast<std::size_t>(height));
        std::vector<std::uint8_t> sub(row_size);
        std::vector<std::uint8_t> up(row_size);
        for (int y = 0; y < height; y++) {
            const std::uint8_t* row = rgb.data() + static_cast<std::size_t>(y) * row_size;
            const std::uint8_t* above = y > 0 ? row - row_size : nullptr;
            const std::vector<std::uint8_t> none(row, row + row_size);
            for (std::size_t i = 0; i < row_size; i++) {
                sub[i] = static_cast<std::uint8_t>(row[i] - (i >= 3 ? row[i - 3] : 0));
                up[i] = static_cast<std::uint8_t>(row[i] - (above != nullptr ? above[i] : 0));
            }
            const int none_cost = Filter_cost(none);
            const int sub_cost = Filter_cost(sub);
            const int up_cost = Filter_cost(up);
            if (sub_cost <= none_cost && sub_cost <= up_cost) {
                filtered.push_back(1);
                filtered.insert(filtered.end(), sub.begin(), sub.end());
            } else if (up_cost <= none_cost) {
                filtered.push_back(2);
                filtered.insert(filtered.end(), up.begin(), up.end());
            } else {
                filtered.push_back(0);
                filtered.insert(filtered.end(), none.begin(), none.end());
            }
        }
        return filtered;
    }
}

namespace util {

    std::string Encode_png(int width, int height, std::span<const std::uint8_t> rgb) {
        if (width <= 0 || height <= 0 || width > 100'000 || height > 100'000) {
            throw std::runtime_error("A picture needs a size from 1 to 100000 pixels");
        }
        if (rgb.size() != static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3) {
            throw std::runtime_error("The pixels do not fit the size of the picture");
        }
        std::string file = "\x89PNG\r\n\x1A\n";
        std::string header;
        Add_uint32(header, static_cast<std::uint32_t>(width));
        Add_uint32(header, static_cast<std::uint32_t>(height));
        header += std::string("\x08\x02\x00\x00\x00", 5); // 8 bits, RGB, deflate, normal filters, not interlaced
        Add_chunk(file, "IHDR", header);

        const std::vector<std::uint8_t> filtered = Filter_rows(width, height, rgb);
        std::string data = "\x78\x01"; // zlib: deflate with a 32 KB window
        data += Deflate(filtered);
        Add_uint32(data, Adler32(filtered));
        Add_chunk(file, "IDAT", data);
        Add_chunk(file, "IEND", "");
        return file;
    }

    void Write_png(const std::filesystem::path& file_path, int width, int height, std::span<const std::uint8_t> rgb) {
        Write_file(file_path, Encode_png(width, height, rgb));
    }
}
