#include "task_manager.h"

#include <algorithm>
#include <limits>
#include <ranges>
#include <utility>

namespace tasktrackercli
{
    TaskManager::TaskManager(TaskManagerState state) : tasks_(std::move(state.tasks)), nextId_(state.nextId) {}

    TaskManagerState TaskManager::snapshot() const { return TaskManagerState{tasks_, nextId_}; }

    std::span<const Task> TaskManager::tasks() const noexcept { return std::span<const Task>{tasks_}; }

    AddTaskResult TaskManager::add(std::string title, std::string description)
    {
        if (title.empty())
        {
            return std::unexpected{TaskError::emptyTitle};
        }

        if (nextId_ == 0)
        {
            return std::unexpected{TaskError::idOverflow};
        }

        TaskId assignedId = nextId_;

        const auto createdTaskTime = std::chrono::system_clock::now();

        Task newTask = {assignedId,       std::move(title), std::move(description),
                        TaskStatus::todo, createdTaskTime,  createdTaskTime};

        tasks_.push_back(std::move(newTask));

        if (assignedId == std::numeric_limits<TaskId>::max())
        {
            nextId_ = 0;
        }
        else
        {
            ++nextId_;
        }

        return assignedId;
    }

    TaskMutationResult TaskManager::remove(TaskId id)
    {
        if (id == 0)
        {
            return std::unexpected{TaskError::invalidId};
        }

        auto it = findTask(id);

        if (it != tasks_.end())
        {
            tasks_.erase(it);
            return {};
        }

        return std::unexpected{TaskError::missingTask};
    }
    TaskMutationResult TaskManager::rename(TaskId id, std::string newTitle)
    {
        if (id == 0)
        {
            return std::unexpected{TaskError::invalidId};
        }

        if (newTitle.empty())
        {
            return std::unexpected{TaskError::emptyTitle};
        }

        auto it = findTask(id);

        if (it == tasks_.end())
        {
            return std::unexpected{TaskError::missingTask};
        }

        if (it->title == newTitle)
        {
            return std::unexpected{TaskError::noChange};
        }

        const auto changedAt = std::chrono::system_clock::now();
        it->title = std::move(newTitle);
        it->updatedAt = changedAt;
        return {};
    }

    TaskMutationResult TaskManager::updateDescription(TaskId id, std::string newDescription)
    {
        if (id == 0)
        {
            return std::unexpected{TaskError::invalidId};
        }

        auto it = findTask(id);

        if (it == tasks_.end())
        {
            return std::unexpected{TaskError::missingTask};
        }

        if (it->description == newDescription)
        {
            return std::unexpected{TaskError::noChange};
        }

        const auto changedAt = std::chrono::system_clock::now();
        it->description = std::move(newDescription);
        it->updatedAt = changedAt;
        return {};
    }

    TaskMutationResult TaskManager::updateStatus(TaskId id, TaskStatus newStatus)
    {
        if (id == 0)
        {
            return std::unexpected{TaskError::invalidId};
        }

        auto it = findTask(id);

        if (it == tasks_.end())
        {
            return std::unexpected{TaskError::missingTask};
        }

        if (it->status == newStatus)
        {
            return std::unexpected{TaskError::noChange};
        }
        const auto changedAt = std::chrono::system_clock::now();
        it->status = newStatus;
        it->updatedAt = changedAt;
        return {};
    }

    std::vector<Task>::iterator TaskManager::findTask(TaskId id) noexcept
    {
        return std::ranges::find_if(tasks_, [id](const Task& task) { return task.id == id; });
    }
} // namespace tasktrackercli
