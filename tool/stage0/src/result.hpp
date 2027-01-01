// Error and Result: how every operation that can fail reports it.
// Result has the same interface as the planned core::Result.
#pragma once

#include <optional>
#include <string>
#include <utility>

struct Error {
    std::string message;
    std::string file{};  // empty if the error is not about a file
    int line = 0;        // 0 if unknown
    std::string note{};  // extra advice, may be empty
};

template <class T>
class [[nodiscard]] Result {
public:
    Result(T value) : value_(std::move(value)) {}
    Result(Error error) : error_(std::move(error)) {}

    explicit operator bool() const { return value_.has_value(); }
    T& operator*() { return *value_; }
    const T& operator*() const { return *value_; }
    T* operator->() { return &*value_; }
    const T* operator->() const { return &*value_; }
    const Error& error() const { return error_; }

private:
    std::optional<T> value_;
    Error error_;
};

template <>
class [[nodiscard]] Result<void> {
public:
    Result() = default;
    Result(Error error) : error_(std::move(error)) {}

    explicit operator bool() const { return !error_; }
    const Error& error() const { return *error_; }

private:
    std::optional<Error> error_;
};
