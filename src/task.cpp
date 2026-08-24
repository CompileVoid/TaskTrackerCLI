#include "task.h"


std::string_view tasktrackercli::toString(TaskStatus status) noexcept
{
    switch (status)
    {
    case TaskStatus::todo:
        {
            return "todo";
        }
    case TaskStatus::inProgress:
        {
            return "in-progress";
        }
    case TaskStatus::done:
        {
            return "done";
        }
    default:
        {
            return "unknown";
        }
    }
}
std::optional<tasktrackercli::TaskStatus> tasktrackercli::taskStatusFromString(std::string_view text) noexcept
{
    if (text == "todo")
    {
        return TaskStatus::todo;
    }
    else if (text == "in-progress")
    {
        return TaskStatus::inProgress;
    }
    else if (text == "done")
    {
        return TaskStatus::done;
    }
    return std::nullopt;
}