#pragma once

#include <string>

namespace core {

enum class ErrorCode {
    Ok = 0,
    InvalidArgument,
    NotFound,
    IoError,
    Unknown
};

struct Error {
    ErrorCode code = ErrorCode::Ok;
    std::wstring message;
    bool ok() const { return code == ErrorCode::Ok; }
};

Error makeError(ErrorCode code, std::wstring message);
const wchar_t* errorCodeName(ErrorCode code);

} // namespace core