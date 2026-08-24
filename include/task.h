#pragma once
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace tasktrackercli
{
    using TaskId = std::uint64_t;

    enum class TaskStatus
    {
        todo,
        inProgress,
        done
    };

    struct Task
    {
        TaskId id{};
        std::string title{};
        std::string description{};
        TaskStatus status{TaskStatus::todo};
        std::chrono::system_clock::time_point createdAt{};
        std::chrono::system_clock::time_point updatedAt{};
    };

    [[nodiscard]]
    std::string_view toString(TaskStatus status) noexcept;

    [[nodiscard]]
    std::optional<TaskStatus> taskStatusFromString(std::string_view text) noexcept;
} // namespace tasktrackercli
