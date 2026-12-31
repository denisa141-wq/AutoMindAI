#include "ai/document_processor.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "test_temp_directory.hpp"
using namespace automind::ai;

int main() {
    DocumentProcessor processor({1024, 32, 6, 20});
    auto plain = processor.process({"doc-1", "Plain", "memory://plain", DocumentFormat::PlainText,
                                    "First paragraph with useful information.\r\n\r\nSecond paragraph."});
    assert(plain.success);
    assert(!plain.chunks.empty());
    assert(plain.chunks.front().document_id == "doc-1");
    assert(plain.chunks.front().id == "doc-1:0");
    assert(plain.extracted_text.find('\r') == std::string::npos);

    auto html = processor.process({"doc-2", "HTML", "file.html", DocumentFormat::Html,
                                   "<html><body><h1>Engine</h1><p>Power &amp; torque</p><script>secret()</script></body></html>"});
    assert(html.success);
    assert(html.extracted_text.find("Engine") != std::string::npos);
    assert(html.extracted_text.find("Power & torque") != std::string::npos);
    assert(html.extracted_text.find("secret") == std::string::npos);

    auto empty = processor.process({"", "Title", "source", DocumentFormat::PlainText, "text"});
    assert(!empty.success);
    auto invalid_utf8 = processor.process({"doc-3", "Bad", "source", DocumentFormat::PlainText, std::string("bad\xff", 4)});
    assert(!invalid_utf8.success);
    auto too_large = DocumentProcessor({3, 8, 1, 5}).process(
        {"doc-4", "Large", "source", DocumentFormat::PlainText, "four"});
    assert(!too_large.success);
    auto no_text = processor.process({"doc-5", "Empty HTML", "source", DocumentFormat::Html, "<script>hidden</script>"});
    assert(!no_text.success);

    const auto root = automindai::test_support::unique_temp_path("automindai_0240_tests");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root);
    const auto file = root / "sample.txt";
    { std::ofstream out(file, std::ios::binary); out << "File based document."; }
    auto from_file = processor.process_file(file, DocumentFormat::PlainText, "file-doc");
    assert(from_file.success);
    assert(from_file.chunks.front().title == "sample.txt");
    std::filesystem::remove_all(root, ec);

    std::cout << "All document processor tests passed\n";
}
