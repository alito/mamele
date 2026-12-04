#include <array>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>

#include "learning-environment-utils.h"

namespace {

constexpr char score_description_filename[] = "score_description.txt";
constexpr char gameover_description_filename[] = "gameover_description.txt";

// Keep the source location with a record for validation diagnostics.
struct description_record {
    std::filesystem::path filename;
    std::string text;
    size_t line_number = 0;
};

// Strip whitespace around labels and fields, including CRLF line endings.
std::string_view trim(std::string_view text)
{
    constexpr std::string_view whitespace = " \t\r\n";
    const size_t first = text.find_first_not_of(whitespace);
    if (first == std::string_view::npos) return {};
    return text.substr(first, text.find_last_not_of(whitespace) - first + 1);
}

// Treat directory strings literally, except for a leading tilde denoting the current user's home.
std::filesystem::path description_path(std::string_view directory, const char *filename)
{
    if (directory != "~" && !directory.starts_with("~/")) return std::filesystem::path(directory) / filename;
    const char *home = std::getenv("HOME");
    if (!home || !*home) return {};
    return std::filesystem::path(std::string(home) + std::string(directory.substr(1))) / filename;
}

// Read from the first available file in the configured directory, home directory, or current directory.
description_record find_description_for_game(const char *filename, const std::string &directory,
        const std::string &game_name)
{
    std::ifstream input;
    std::filesystem::path path;
    for (std::string_view candidate : {std::string_view(directory), std::string_view("~/.le"), std::string_view(".")}) {
        if (candidate.empty()) continue;
        path = description_path(candidate, filename);
        if (path.empty()) continue;
        // A directory named like a description file should not prevent trying the fallback paths.
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error)) continue;
        input.open(path);
        if (input.is_open()) break;
    }
    if (!input.is_open()) {
        std::cerr << "Could not find '" << filename << "'\n";
        return {};
    }

    bool game_matches = false;
    size_t line_number = 0;
    std::string line;
    while (std::getline(input, line)) {
        ++line_number;
        const std::string_view text = trim(line);
        if (text.empty() || text.front() == '#') continue;

        // Consecutive game labels can share the next record. A truncated record starting
        // with '@' still belongs to this group, even when it ends with a colon.
        if (text.front() != '@' && text.find(':') == text.size() - 1) {
            game_matches |= trim(text.substr(0, text.size() - 1)) == game_name;
        } else if (game_matches) {
            return {path, std::string(text), line_number};
        }
    }
    std::cerr << "Didn't find an entry for " << game_name << " in " << path << '\n';
    return {};
}

// Split the common @:cpu:space:address layout and its two format-specific fields.
bool split_description(std::string_view text, std::array<std::string_view, 5> &fields)
{
    if (!text.starts_with("@:")) return false;
    text.remove_prefix(2);
    for (size_t index = 0; index < fields.size(); ++index) {
        const size_t separator = text.find(':');
        if ((separator == std::string_view::npos) != (index == fields.size() - 1)) return false;
        fields[index] = trim(text.substr(0, separator));
        if (fields[index].empty()) return false;
        if (separator != std::string_view::npos) text.remove_prefix(separator + 1);
    }
    return true;
}

// Require the whole field to be a decimal number that fits in the destination type.
bool parse_number(std::string_view text, u32 &value)
{
    if (text.starts_with('+')) text.remove_prefix(1);
    const char *end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

} // anonymous namespace

// Parse the CPU, address, width and encoding of a score observation.
le_score_memory_description get_score_details(const std::string &game_name, const std::string &directory)
{
    const description_record record = find_description_for_game(score_description_filename, directory, game_name);
    if (record.text.empty()) return {};


    /* we are looking in a file that looks like this
    wakichuki:
    parramata:
    @:maincpu:program:4433:4:hexreadable
    */

    std::array<std::string_view, 5> fields;
    u32 address, byte_count;
    // Each hexreadable byte holds two digits. Keep the decoded score within the agent API's int.
    constexpr u32 max_score_bytes = std::numeric_limits<int>::digits10 / 2;
    if (!split_description(record.text, fields) || !parse_number(fields[2], address)
            || !parse_number(fields[3], byte_count) || !byte_count || byte_count > max_score_bytes
            || fields[4] != "hexreadable") {
        std::cerr << record.filename << ':' << record.line_number << ": invalid score entry for " << game_name
            << " (expected @:cpu:space:address:bytes:hexreadable with 1 to " << max_score_bytes << " bytes)\n";
        return {};
    }

    le_score_memory_description score;
    score.cpu = fields[0];
    score.address_space_name = fields[1];
    score.address = address;
    score.number_of_bytes = byte_count;
    score.encoding = LE_ENCODING_HEXREADABLE;
    return score;
}

// Parse the CPU, address, bit and polarity of a game-over observation.
le_gameover get_gameover_details(const std::string &game_name, const std::string &directory)
{
    const description_record record = find_description_for_game(gameover_description_filename, directory, game_name);
    if (record.text.empty()) return {};

    /* we are looking in a file that looks like this
        wakichuki:
        parramata:
        @:maincpu:program:16389:1:1
    */


    std::array<std::string_view, 5> fields;
    u32 address, bit, polarity;
    if (!split_description(record.text, fields) || !parse_number(fields[2], address)
            || !parse_number(fields[3], bit) || bit > 7 || !parse_number(fields[4], polarity) || polarity > 1) {
        std::cerr << record.filename << ':' << record.line_number << ": invalid game-over entry for " << game_name
            << " (expected @:cpu:space:address:bit:polarity with bit 0 to 7 and polarity 0 or 1)\n";
        return {};
    }

    le_gameover gameover;
    gameover.cpu = fields[0];
    gameover.address_space_name = fields[1];
    gameover.address = address;
    gameover.bit = u8(bit);
    gameover.on = polarity != 0;
    return gameover;
}
