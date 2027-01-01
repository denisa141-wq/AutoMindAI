#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace automindai {

struct FileReplacement {
    std::string relative_path;
    std::string original_content;
    std::string replacement_content;
};

class UnifiedDiffGenerator final {
public:
    [[nodiscard]] static bool write_patch(
        const std::filesystem::path& source_workspace,
        const std::vector<FileReplacement>& replacements,
        const std::filesystem::path& patch_path,
        std::string& error);
};

} // namespace automindai
