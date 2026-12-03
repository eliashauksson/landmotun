#pragma once

// What an action throws, as a message for the user. The worker thread and the
// app's buttons report failures in the same words.

#include <exception>
#include <new>
#include <optional>
#include <string>

namespace lm {

// Runs action. Nothing it throws gets out: it is returned as
// "<name> failed: ...".
template <typename Action>
std::optional<std::string> failure_of(const std::string& name, Action action) {
    try {
        action();
        return std::nullopt;
    } catch (const std::bad_alloc&) {
        return name + " failed: not enough memory";
    } catch (const std::exception& error) {
        return name + " failed: " + error.what();
    } catch (...) {
        return name + " failed: unknown error";
    }
}

}  // namespace lm
