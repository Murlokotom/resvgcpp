// Port of svgtypes/src/error.rs

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <variant>
#include <ostream>

namespace svgtypes {

/// List of all errors.
struct Error {
    enum class Kind {
        UnexpectedEndOfStream,
        UnexpectedData,
        InvalidValue,
        InvalidIdent,
        InvalidChar,
        InvalidString,
        InvalidNumber,
    };

    Kind kind = Kind::UnexpectedEndOfStream;
    size_t pos = 0;
    std::vector<uint8_t> chars; // for InvalidChar: [actual, expected...]
    std::vector<std::string> strings; // for InvalidString: [actual, expected...]

    static Error UnexpectedEndOfStream() { return {Kind::UnexpectedEndOfStream, 0, {}, {}}; }
    static Error UnexpectedData(size_t pos) { return {Kind::UnexpectedData, pos, {}, {}}; }
    static Error InvalidValue() { return {Kind::InvalidValue, 0, {}, {}}; }
    static Error InvalidIdent() { return {Kind::InvalidIdent, 0, {}, {}}; }
    static Error InvalidChar(std::vector<uint8_t> chars, size_t pos) { return {Kind::InvalidChar, pos, std::move(chars), {}}; }
    static Error InvalidString(std::vector<std::string> strings, size_t pos) { return {Kind::InvalidString, pos, {}, std::move(strings)}; }
    static Error InvalidNumber(size_t pos) { return {Kind::InvalidNumber, pos, {}, {}}; }

    bool operator==(const Error& o) const = default;
};

std::string to_string(const Error& e);
inline std::ostream& operator<<(std::ostream& os, const Error& e) { return os << to_string(e); }

template<typename T, typename E = Error>
struct Result {
    std::variant<T, E> v;
    Result(T val) : v(std::move(val)) {}
    Result(E e) : v(std::move(e)) {}
    bool is_ok() const { return std::holds_alternative<T>(v); }
    bool is_err() const { return std::holds_alternative<E>(v); }
    T& unwrap() & { return std::get<T>(v); }
    const T& unwrap() const& { return std::get<T>(v); }
    T&& unwrap() && { return std::get<T>(std::move(v)); }
    E& unwrap_err() & { return std::get<E>(v); }
    const E& unwrap_err() const& { return std::get<E>(v); }
    T* ok() { return std::get_if<T>(&v); }
    const T* ok() const { return std::get_if<T>(&v); }
    E* err() { return std::get_if<E>(&v); }
    const E* err() const { return std::get_if<E>(&v); }
};

template<typename E>
struct Result<void, E> {
    std::variant<std::monostate, E> v;
    Result() : v(std::monostate{}) {}
    Result(E e) : v(std::move(e)) {}
    bool is_ok() const { return std::holds_alternative<std::monostate>(v); }
    bool is_err() const { return std::holds_alternative<E>(v); }
    E& unwrap_err() & { return std::get<E>(v); }
    const E& unwrap_err() const& { return std::get<E>(v); }
    E* err() { return std::get_if<E>(&v); }
    const E* err() const { return std::get_if<E>(&v); }
};

} // namespace svgtypes