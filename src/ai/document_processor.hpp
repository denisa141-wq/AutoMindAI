#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace automind::ai {

enum class DocumentFormat { PlainText, Markdown, Html };

struct DocumentInput {
    std::string id;
    std::string title;
    std::string source;
    DocumentFormat format{DocumentFormat::PlainText};
    std::string content;
};

struct DocumentChunk {
    std::string id;
    std::string document_id;
    std::string title;
    std::string source;
    std::size_t ordinal{0};
    std::string text;
};

struct DocumentProcessorOptions {
    std::size_t max_input_bytes{8U * 1024U * 1024U};
    std::size_t chunk_size_bytes{2048};
    std::size_t overlap_bytes{160};
    std::size_t max_chunks{10000};
};

struct DocumentProcessingResult {
    bool success{false};
    std::string error;
    std::string extracted_text;
    std::vector<DocumentChunk> chunks;
};

class DocumentProcessor final {
public:
    explicit DocumentProcessor(DocumentProcessorOptions options = {});

    DocumentProcessingResult process(const DocumentInput& input) const;
    DocumentProcessingResult process_file(const std::filesystem::path& path,
                                          DocumentFormat format,
                                          std::string document_id,
                                          std::string title = {}) const;

private:
    DocumentProcessorOptions options_;
};

} // namespace automind::ai
