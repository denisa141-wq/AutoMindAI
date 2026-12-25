#include "installer/archive_path_policy.hpp"

#include <cassert>

using automind::installer::is_safe_archive_entry;

int main() {
    assert(is_safe_archive_entry("models/weights.bin"));
    assert(is_safe_archive_entry("runtime\\onnxruntime.dll"));
    assert(is_safe_archive_entry("config/default.ini"));
    assert(is_safe_archive_entry("empty-directory/"));

    assert(!is_safe_archive_entry(""));
    assert(!is_safe_archive_entry("/etc/passwd"));
    assert(!is_safe_archive_entry("\\\\server\\share\\payload.exe"));
    assert(!is_safe_archive_entry("C:\\Windows\\system.ini"));
    assert(!is_safe_archive_entry("../outside.txt"));
    assert(!is_safe_archive_entry("models/../../outside.txt"));
    assert(!is_safe_archive_entry("models\\..\\outside.txt"));
    assert(!is_safe_archive_entry("file.txt:secret"));
    assert(!is_safe_archive_entry("bad\nname.dll"));
    assert(!is_safe_archive_entry("models//weights.bin"));
    assert(!is_safe_archive_entry("models/./weights.bin"));

    return 0;
}
