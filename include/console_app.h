#pragma once

#include "task_manager.h"

#include <iosfwd>
#include <string>
#include <string_view>

namespace tasktrackercli
{
    class ConsoleApp
    {
    public:
        ConsoleApp(TaskManager& manager, std::istream& input, std::ostream& output) noexcept;

        void run();

    private:
        [[nodiscard]] bool readLine(std::string_view prompt, std::string& value);

        void printMenu() const;
        void listTasks() const;

        [[nodiscard]] bool addTask();
        [[nodiscard]] bool removeTask();
        [[nodiscard]] bool renameTask();
        [[nodiscard]] bool updateDescription();
        [[nodiscard]] bool updateStatus();

        void printTaskError(TaskError error) const;

        TaskManager& manager_;
        std::istream& input_;
        std::ostream& output_;
    };
} // namespace tasktrackercli
