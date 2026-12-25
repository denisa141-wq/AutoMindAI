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
    assert(!is_safe_archive_entry("invalid?.dll"));
    assert(!is_safe_archive_entry("folder/name|stream"));
    assert(!is_safe_archive_entry("models//weights.bin"));
    assert(!is_safe_archive_entry("models/./weights.bin"));
    assert(!is_safe_archive_entry("NUL"));
    assert(!is_safe_archive_entry("con.txt"));
    assert(!is_safe_archive_entry("folder/COM1.log"));
    assert(!is_safe_archive_entry("com9"));
    assert(!is_safe_archive_entry("folder/lPt1.txt"));
    assert(!is_safe_archive_entry("aux.log"));
    assert(!is_safe_archive_entry("trailing-dot."));
    assert(!is_safe_archive_entry("trailing-space "));

    return 0;
}
