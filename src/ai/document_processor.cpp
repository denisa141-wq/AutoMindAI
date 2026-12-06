#include "ai/document_processor.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <limits>
#include <system_error>
#include <utility>

namespace automind::ai {
namespace {

bool valid_utf8(const std::string& value) {
    std::size_t i = 0;
    while (i < value.size()) {
        const auto c = static_cast<unsigned char>(value[i]);
        if (c <= 0x7fU) { ++i; continue; }
        std::size_t count = 0;
        unsigned int code = 0;
        if ((c & 0xe0U) == 0xc0U) { count = 1; code = c & 0x1fU; if (code < 2U) return false; }
        else if ((c & 0xf0U) == 0xe0U) { count = 2; code = c & 0x0fU; }
        else if ((c & 0xf8U) == 0xf0U) { count = 3; code = c & 0x07U; }
        else return false;
        if (i + count >= value.size()) return false;
        for (std::size_t j = 1; j <= count; ++j) {
            const auto next = static_cast<unsigned char>(value[i + j]);
            if ((next & 0xc0U) != 0x80U) return false;
            code = (code << 6U) | (next & 0x3fU);
        }
        if ((count == 2 && code < 0x800U) || (count == 3 && code < 0x10000U) ||
            code > 0x10ffffU || (code >= 0xd800U && code <= 0xdfffU)) return false;
        i += count + 1;
    }
    return true;
}

std::string lower_ascii(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

void append_codepoint(std::string& out, unsigned int cp) {
    if (cp <= 0x7fU) out.push_back(static_cast<char>(cp));
    else if (cp <= 0x7ffU) {
        out.push_back(static_cast<char>(0xc0U | (cp >> 6U)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3fU)));
    } else if (cp <= 0xffffU && !(cp >= 0xd800U && cp <= 0xdfffU)) {
        out.push_back(static_cast<char>(0xe0U | (cp >> 12U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3fU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3fU)));
    } else if (cp <= 0x10ffffU) {
        out.push_back(static_cast<char>(0xf0U | (cp >> 18U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3fU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3fU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3fU)));
    }
}

std::string decode_entities(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        if (text[i] != '&') { out.push_back(text[i++]); continue; }
        const auto semicolon = text.find(';', i + 1);
        if (semicolon == std::string::npos || semicolon - i > 12) { out.push_back(text[i++]); continue; }
        const auto entity = text.substr(i + 1, semicolon - i - 1);
        if (entity == "amp") out.push_back('&');
        else if (entity == "lt") out.push_back('<');
        else if (entity == "gt") out.push_back('>');
        else if (entity == "quot") out.push_back('"');
        else if (entity == "apos" || entity == "#39") out.push_back('\'');
        else if (entity == "nbsp") out.push_back(' ');
        else if (!entity.empty() && entity[0] == '#') {
            try {
                const bool hex = entity.size() > 2 && (entity[1] == 'x' || entity[1] == 'X');
                const auto digits = entity.substr(hex ? 2 : 1);
                std::size_t used = 0;
                const auto cp = std::stoul(digits, &used, hex ? 16 : 10);
                if (used != digits.size() || cp == 0 || cp > 0x10ffffUL || (cp >= 0xd800UL && cp <= 0xdfffUL)) {
                    out.append(text, i, semicolon - i + 1);
                } else append_codepoint(out, static_cast<unsigned int>(cp));
            } catch (...) { out.append(text, i, semicolon - i + 1); }
        } else out.append(text, i, semicolon - i + 1);
        i = semicolon + 1;
    }
    return out;
}

std::string strip_html(const std::string& html) {
    const auto lowered = lower_ascii(html);
    std::string visible;
    visible.reserve(html.size());
    for (std::size_t i = 0; i < html.size();) {
        if (html[i] == '<') {
            const auto close = html.find('>', i + 1);
            if (close == std::string::npos) { visible.push_back(' '); ++i; continue; }
            const auto tag = lowered.substr(i, close - i + 1);
            const bool hidden = tag.rfind("<script", 0) == 0 || tag.rfind("<style", 0) == 0;
            if (hidden) {
                const auto name_end = tag.find_first_of(" \t\r\n>", 1);
                const auto name = tag.substr(1, name_end == std::string::npos ? tag.size() - 2 : name_end - 1);
                const auto end_tag = "</" + name;
                const auto end_start = lowered.find(end_tag, close + 1);
                if (end_start == std::string::npos) return visible;
                const auto end_close = html.find('>', end_start);
                i = end_close == std::string::npos ? html.size() : end_close + 1;
                visible.push_back(' ');
            } else {
                visible.push_back(' ');
                i = close + 1;
            }
        } else visible.push_back(html[i++]);
    }
    return decode_entities(visible);
}

std::string normalize_text(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    bool previous_space = false;
    for (std::size_t i = 0; i < input.size(); ++i) {
        char c = input[i];
        if (c == '\r') {
            if (i + 1 < input.size() && input[i + 1] == '\n') ++i;
            c = '\n';
        }
        if (c == '\t') c = ' ';
        if (c == '\n') {
            while (!out.empty() && out.back() == ' ') out.pop_back();
            if (out.empty() || out.back() != '\n') out.push_back('\n');
            previous_space = true;
        } else if (c == ' ') {
            if (!previous_space && !out.empty() && out.back() != '\n') out.push_back(' ');
            previous_space = true;
        } else {
            out.push_back(c);
            previous_space = false;
        }
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '\n')) out.pop_back();
    std::size_t first = 0;
    while (first < out.size() && (out[first] == ' ' || out[first] == '\n')) ++first;
    if (first != 0) out.erase(0, first);
    return out;
}

std::size_t safe_boundary(const std::string& text, std::size_t position) {
    position = std::min(position, text.size());
    while (position > 0 && position < text.size() &&
           (static_cast<unsigned char>(text[position]) & 0xc0U) == 0x80U) --position;
    return position;
}

std::vector<std::string> split_chunks(const std::string& text, const DocumentProcessorOptions& options) {
    std::vector<std::string> chunks;
    std::size_t start = 0;
    while (start < text.size()) {
        if (chunks.size() >= options.max_chunks) return {};
        auto end = std::min(start + options.chunk_size_bytes, text.size());
        if (end < text.size()) {
            const auto floor = start + options.chunk_size_bytes / 2;
            const auto whitespace = text.find_last_of(" \n\t", end);
            if (whitespace != std::string::npos && whitespace > floor) end = whitespace;
        }
        end = safe_boundary(text, end);
        if (end <= start) end = safe_boundary(text, std::min(start + options.chunk_size_bytes, text.size()));
        if (end <= start) return {};
        auto chunk = text.substr(start, end - start);
        while (!chunk.empty() && (chunk.back() == ' ' || chunk.back() == '\n')) chunk.pop_back();
        if (!chunk.empty()) chunks.push_back(std::move(chunk));
        if (end >= text.size()) break;
        const auto overlap_start = end > options.overlap_bytes ? end - options.overlap_bytes : start;
        auto next = safe_boundary(text, overlap_start);
        const auto next_space = text.find_first_of(" \n\t", next);
        if (next_space != std::string::npos && next_space < end) next = next_space + 1;
        while (next < text.size() && (text[next] == ' ' || text[next] == '\n' || text[next] == '\t')) ++next;
        if (next <= start) next = end;
        start = next;
    }
    return chunks;
}

} // namespace

DocumentProcessor::DocumentProcessor(DocumentProcessorOptions options) : options_(options) {}

DocumentProcessingResult DocumentProcessor::process(const DocumentInput& input) const {
    if (input.id.empty() || input.title.empty() || input.source.empty())
        return {false, "Document id, title and source are required", {}, {}};
    if (options_.max_input_bytes == 0 || options_.chunk_size_bytes == 0 || options_.max_chunks == 0 ||
        options_.overlap_bytes >= options_.chunk_size_bytes)
        return {false, "Invalid document processor limits", {}, {}};
    if (input.content.empty()) return {false, "Document content is empty", {}, {}};
    if (input.content.size() > options_.max_input_bytes)
        return {false, "Document exceeds configured input size limit", {}, {}};
    if (!valid_utf8(input.content)) return {false, "Document is not valid UTF-8", {}, {}};

    std::string extracted;
    switch (input.format) {
        case DocumentFormat::PlainText:
        case DocumentFormat::Markdown: extracted = input.content; break;
        case DocumentFormat::Html: extracted = strip_html(input.content); break;
        default: return {false, "Unsupported document format", {}, {}};
    }
    extracted = normalize_text(extracted);
    if (extracted.empty()) return {false, "Document contains no extractable text", {}, {}};
    auto pieces = split_chunks(extracted, options_);
    if (pieces.empty()) return {false, "Document exceeds configured chunk count or cannot be split", {}, {}};

    DocumentProcessingResult result;
    result.success = true;
    result.extracted_text = std::move(extracted);
    result.chunks.reserve(pieces.size());
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        DocumentChunk chunk;
        chunk.id = input.id + ":" + std::to_string(i);
        chunk.document_id = input.id;
        chunk.title = input.title;
        chunk.source = input.source;
        chunk.ordinal = i;
        chunk.text = std::move(pieces[i]);
        result.chunks.push_back(std::move(chunk));
    }
    return result;
}

DocumentProcessingResult DocumentProcessor::process_file(const std::filesystem::path& path,
                                                           DocumentFormat format,
                                                           std::string document_id,
                                                           std::string title) const {
    if (path.empty()) return {false, "Document path must not be empty", {}, {}};
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) return {false, "Cannot inspect document file: " + ec.message(), {}, {}};
    if (size == 0) return {false, "Document file is empty", {}, {}};
    if (size > options_.max_input_bytes) return {false, "Document file exceeds configured input size limit", {}, {}};
    std::ifstream input(path, std::ios::binary);
    if (!input) return {false, "Cannot open document file", {}, {}};
    std::string content(static_cast<std::size_t>(size), '\0');
    input.read(content.data(), static_cast<std::streamsize>(content.size()));
    if (!input || input.peek() != std::char_traits<char>::eof())
        return {false, "Cannot read document file completely", {}, {}};
    if (title.empty()) title = path.filename().string();
    return process({std::move(document_id), std::move(title), path.string(), format, std::move(content)});
}

} // namespace automind::ai
