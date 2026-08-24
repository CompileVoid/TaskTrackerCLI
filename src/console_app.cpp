#include "console_app.h"

#include <charconv>
#include <istream>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace
{
    [[nodiscard]] bool isAsciiWhitespace(char character) noexcept
    {
        return character == ' ' || character == '\t' || character == '\n' || character == '\r';
    }

    [[nodiscard]] std::string_view trimAsciiWhitespace(std::string_view text) noexcept
    {
        while (!text.empty() && isAsciiWhitespace(text.front()))
        {
            text.remove_prefix(1);
        }

        while (!text.empty() && isAsciiWhitespace(text.back()))
        {
            text.remove_suffix(1);
        }

        return text;
    }

    [[nodiscard]] std::optional<std::uint64_t> parseUnsigned(std::string_view text) noexcept
    {
        text = trimAsciiWhitespace(text);
        if (text.empty())
        {
            return std::nullopt;
        }

        std::uint64_t value{};
        const char* const first = text.data();
        const char* const last = first + text.size();
        const auto [pointer, error] = std::from_chars(first, last, value);

        if (error != std::errc{} || pointer != last)
        {
            return std::nullopt;
        }

        return value;
    }
} // namespace

namespace tasktrackercli
{
    ConsoleApp::ConsoleApp(TaskManager& manager, std::istream& input, std::ostream& output) noexcept :
        manager_(manager), input_(input), output_(output)
    {
    }

    void ConsoleApp::run()
    {
        while (true)
        {
            printMenu();

            std::string choiceText;
            if (!readLine("Choice: ", choiceText))
            {
                return;
            }

            const auto choice = parseUnsigned(choiceText);
            if (!choice.has_value() || *choice > 6)
            {
                output_ << "Error: enter a number from 0 to 6.\n";
                continue;
            }

            bool inputAvailable = true;

            switch (*choice)
            {
            case 0:
                output_ << "Goodbye.\n";
                return;
            case 1:
                listTasks();
                break;
            case 2:
                inputAvailable = addTask();
                break;
            case 3:
                inputAvailable = removeTask();
                break;
            case 4:
                inputAvailable = renameTask();
                break;
            case 5:
                inputAvailable = updateDescription();
                break;
            case 6:
                inputAvailable = updateStatus();
                break;
            default:
                break;
            }

            if (!inputAvailable)
            {
                return;
            }
        }
    }

    bool ConsoleApp::readLine(std::string_view prompt, std::string& value)
    {
        output_ << prompt;
        output_.flush();

        if (!std::getline(input_, value))
        {
            return false;
        }

        if (!value.empty() && value.back() == '\r')
        {
            value.pop_back();
        }

        return true;
    }

    void ConsoleApp::printMenu() const
    {
        output_ << "\nTask Tracker\n"
                << "1. List tasks\n"
                << "2. Add task\n"
                << "3. Remove task\n"
                << "4. Rename task\n"
                << "5. Update description\n"
                << "6. Update status\n"
                << "0. Exit\n";
    }

    void ConsoleApp::listTasks() const
    {
        const auto tasks = manager_.tasks();
        if (tasks.empty())
        {
            output_ << "No tasks.\n";
            return;
        }

        output_ << "Tasks:\n";
        for (const Task& task : tasks)
        {
            output_ << '#' << task.id << " [" << toString(task.status) << "] " << task.title << '\n'
                    << "  Description: ";

            if (task.description.empty())
            {
                output_ << "(none)";
            }
            else
            {
                output_ << task.description;
            }

            output_ << '\n';
        }
    }

    bool ConsoleApp::addTask()
    {
        std::string title;
        if (!readLine("Title: ", title))
        {
            return false;
        }

        std::string description;
        if (!readLine("Description (optional): ", description))
        {
            return false;
        }

        const auto result = manager_.add(std::move(title), std::move(description));

        if (!result.has_value())
        {
            printTaskError(result.error());
            return true;
        }

        output_ << "Added task #" << *result << ".\n";
        return true;
    }

    bool ConsoleApp::removeTask()
    {
        std::string idText;
        if (!readLine("Task id: ", idText))
        {
            return false;
        }

        const auto parsedId = parseUnsigned(idText);
        if (!parsedId.has_value() || *parsedId == 0)
        {
            output_ << "Error: enter a positive task id.\n";
            return true;
        }

        const TaskId id = *parsedId;
        const auto result = manager_.remove(id);
        if (!result.has_value())
        {
            printTaskError(result.error());
            return true;
        }

        output_ << "Removed task #" << id << ".\n";
        return true;
    }

    bool ConsoleApp::renameTask()
    {
        std::string idText;
        if (!readLine("Task id: ", idText))
        {
            return false;
        }

        const auto parsedId = parseUnsigned(idText);
        if (!parsedId.has_value() || *parsedId == 0)
        {
            output_ << "Error: enter a positive task id.\n";
            return true;
        }

        std::string newTitle;
        if (!readLine("New title: ", newTitle))
        {
            return false;
        }

        const TaskId id = *parsedId;
        const auto result = manager_.rename(id, std::move(newTitle));
        if (!result.has_value())
        {
            printTaskError(result.error());
            return true;
        }

        output_ << "Renamed task #" << id << ".\n";
        return true;
    }

    bool ConsoleApp::updateDescription()
    {
        std::string idText;
        if (!readLine("Task id: ", idText))
        {
            return false;
        }

        const auto parsedId = parseUnsigned(idText);
        if (!parsedId.has_value() || *parsedId == 0)
        {
            output_ << "Error: enter a positive task id.\n";
            return true;
        }

        std::string newDescription;
        if (!readLine("New description (empty clears it): ", newDescription))
        {
            return false;
        }

        const TaskId id = *parsedId;
        const auto result = manager_.updateDescription(id, std::move(newDescription));

        if (!result.has_value())
        {
            printTaskError(result.error());
            return true;
        }

        output_ << "Updated description for task #" << id << ".\n";
        return true;
    }

    bool ConsoleApp::updateStatus()
    {
        std::string idText;
        if (!readLine("Task id: ", idText))
        {
            return false;
        }

        const auto parsedId = parseUnsigned(idText);
        if (!parsedId.has_value() || *parsedId == 0)
        {
            output_ << "Error: enter a positive task id.\n";
            return true;
        }

        std::string statusText;
        if (!readLine("Status (1=todo, 2=in-progress, 3=done): ", statusText))
        {
            return false;
        }

        const auto statusNumber = parseUnsigned(statusText);
        if (!statusNumber.has_value() || *statusNumber < 1 || *statusNumber > 3)
        {
            output_ << "Error: enter a status from 1 to 3.\n";
            return true;
        }

        const TaskStatus status = *statusNumber == 1 ? TaskStatus::todo
            : *statusNumber == 2                     ? TaskStatus::inProgress
                                                     : TaskStatus::done;

        const TaskId id = *parsedId;
        const auto result = manager_.updateStatus(id, status);
        if (!result.has_value())
        {
            printTaskError(result.error());
            return true;
        }

        output_ << "Updated status for task #" << id << " to " << toString(status) << ".\n";
        return true;
    }

    void ConsoleApp::printTaskError(TaskError error) const
    {
        switch (error)
        {
        case TaskError::invalidId:
            output_ << "Error: task id must be greater than 0.\n";
            break;
        case TaskError::missingTask:
            output_ << "Error: task not found.\n";
            break;
        case TaskError::emptyTitle:
            output_ << "Error: title must not be empty.\n";
            break;
        case TaskError::noChange:
            output_ << "Error: task already has that value.\n";
            break;
        case TaskError::idOverflow:
            output_ << "Error: no task ids are available.\n";
            break;
        }
    }
} // namespace tasktrackercli
