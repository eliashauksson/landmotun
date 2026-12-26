#pragma once

// What an action throws, as a message for the user. The worker thread and the
// app's buttons report failures in the same words.

#include <exception>
#include <new>
#include <optional>
#include <string>
#include <utility>

namespace lm {

// Runs action. Nothing it throws gets out: the reason is returned, or nothing if it threw nothing.
template <typename Action>
std::optional<std::string> reason_of(Action action) {
    try {
        action();
        return std::nullopt;
    } catch (const std::bad_alloc&) {
        return "not enough memory";
    } catch (const std::exception& error) {
        return error.what();
    } catch (...) {
        return "unknown error";
    }
}

// The same as "<name> failed: ...".
template <typename Action>
std::optional<std::string> failure_of(const std::string& name, Action action) {
    const std::optional<std::string> reason = reason_of(std::move(action));
    return reason ? std::optional(name + " failed: " + *reason) : std::nullopt;
}

}  // namespace lm
