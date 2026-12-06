#pragma once

#include <string>
#include <utility>

namespace automind::common {

enum class ErrorCode {
    InvalidArgument,
    NotFound,
    AlreadyExists,
    Io,
    Parse,
    InvalidState,
    Internal
};

struct Error {
    ErrorCode code{ErrorCode::Internal};
    std::string message;

    static Error make(ErrorCode code, std::string message) {
        return Error{code, std::move(message)};
    }
};

} // namespace automind::common
