#include "base/core_types.h"

#include <utility>

namespace core {

Error makeError(ErrorCode code, std::wstring message)
{
    return Error{ code, std::move(message) };
}

const wchar_t* errorCodeName(ErrorCode code)
{
    switch (code) {
    case ErrorCode::Ok: return L"Ok";
    case ErrorCode::InvalidArgument: return L"InvalidArgument";
    case ErrorCode::NotFound: return L"NotFound";
    case ErrorCode::IoError: return L"IoError";
    case ErrorCode::Unknown: return L"Unknown";
    }
    return L"Unknown";
}

} // namespace core