#pragma once

#include "task.h"

#include <expected>
#include <span>
#include <string>
#include <vector>

namespace tasktrackercli
{
    enum class TaskError
    {
        invalidId,
        missingTask,
        emptyTitle,
        noChange,
        idOverflow
    };

    using TaskMutationResult = std::expected<void, TaskError>;

    using AddTaskResult = std::expected<TaskId, TaskError>;

    struct TaskManagerState
    {
        std::vector<Task> tasks;
        TaskId nextId{1};
    };

    class TaskManager
    {
    public:
        TaskManager() = default;

        explicit TaskManager(TaskManagerState state);

        [[nodiscard]]
        TaskManagerState snapshot() const;

        [[nodiscard]]
        std::span<const Task> tasks() const noexcept;

        [[nodiscard]]
        AddTaskResult add(std::string title, std::string description);

        [[nodiscard]]
        TaskMutationResult remove(TaskId id);

        [[nodiscard]]
        TaskMutationResult rename(TaskId id, std::string newTitle);

        [[nodiscard]]
        TaskMutationResult updateDescription(TaskId id, std::string newDescription);

        [[nodiscard]]
        TaskMutationResult updateStatus(TaskId id, TaskStatus newStatus);

    private:
        std::vector<Task> tasks_;
        TaskId nextId_{1};

        [[nodiscard]]
        std::vector<Task>::iterator findTask(TaskId id) noexcept;
    };
} // namespace tasktrackercli
