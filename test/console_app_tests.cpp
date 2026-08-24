#include "console_app.h"

#include <chrono>
#include <cstddef>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

namespace
{
    using namespace tasktrackercli;

    class TestRunner
    {
    public:
        void expect(bool condition, std::string_view description)
        {
            if (condition)
            {
                ++passed_;
                return;
            }

            ++failed_;
            std::cerr << "[FAIL] " << description << '\n';
        }

        [[nodiscard]] int finish() const
        {
            std::cout << "Passed: " << passed_
                      << ", failed: " << failed_ << '\n';
            return failed_ == 0 ? 0 : 1;
        }

    private:
        std::size_t passed_{};
        std::size_t failed_{};
    };

    [[nodiscard]] Task makeTask(
        TaskId id,
        std::string title,
        std::string description = {},
        TaskStatus status = TaskStatus::todo)
    {
        const auto created = std::chrono::system_clock::time_point{
            std::chrono::milliseconds{100}};

        return Task{
            id,
            std::move(title),
            std::move(description),
            status,
            created,
            created
        };
    }

    void testExitAndEmptyList(TestRunner& tests)
    {
        TaskManager manager;
        std::istringstream input{"1\n0\n"};
        std::ostringstream output;

        ConsoleApp app{manager, input, output};
        app.run();

        tests.expect(manager.tasks().empty(),
                     "list and exit do not mutate manager");
        tests.expect(output.str().contains("No tasks."),
                     "empty list is reported");
        tests.expect(output.str().contains("Goodbye."),
                     "explicit exit is acknowledged");
    }

    void testAddAndList(TestRunner& tests)
    {
        TaskManager manager;
        std::istringstream input{
            "2\nBuild renderer\nUse Vulkan\n1\n0\n"};
        std::ostringstream output;

        ConsoleApp app{manager, input, output};
        app.run();

        const auto tasks = manager.tasks();
        tests.expect(tasks.size() == 1,
                     "add command creates one task");
        tests.expect(tasks.size() == 1 && tasks[0].id == 1,
                     "add command uses manager-generated id");
        tests.expect(tasks.size() == 1
                         && tasks[0].title == "Build renderer"
                         && tasks[0].description == "Use Vulkan",
                     "add command preserves entered text");
        tests.expect(output.str().contains("Added task #1."),
                     "add success is reported");
        tests.expect(output.str().contains(
                         "#1 [todo] Build renderer"),
                     "list displays id, status and title");
        tests.expect(output.str().contains(
                         "Description: Use Vulkan"),
                     "list displays description");
    }

    void testAllMutations(TestRunner& tests)
    {
        TaskManager manager{TaskManagerState{
            {makeTask(7, "Old", "Old description")},
            8
        }};

        std::istringstream input{
            "4\n7\nNew title\n"
            "5\n7\nNew description\n"
            "6\n7\n3\n"
            "3\n7\n"
            "0\n"};
        std::ostringstream output;

        ConsoleApp app{manager, input, output};
        app.run();

        tests.expect(manager.tasks().empty(),
                     "remove command erases updated task");
        tests.expect(output.str().contains("Renamed task #7."),
                     "rename success is reported");
        tests.expect(output.str().contains(
                         "Updated description for task #7."),
                     "description success is reported");
        tests.expect(output.str().contains(
                         "Updated status for task #7 to done."),
                     "status success is reported");
        tests.expect(output.str().contains("Removed task #7."),
                     "remove success is reported");
    }

    void testInvalidInputAndDomainErrors(TestRunner& tests)
    {
        TaskManager manager{TaskManagerState{
            {makeTask(1, "Same", "Description")},
            2
        }};

        std::istringstream input{
            "word\n"
            "3\n-1\n"
            "3\n999\n"
            "4\n1\nSame\n"
            "6\n1\n4\n"
            "0\n"};
        std::ostringstream output;

        ConsoleApp app{manager, input, output};
        app.run();

        const std::string text = output.str();
        tests.expect(manager.tasks().size() == 1,
                     "invalid commands do not mutate tasks");
        tests.expect(text.contains(
                         "Error: enter a number from 0 to 6."),
                     "invalid menu choice is reported");
        tests.expect(text.contains(
                         "Error: enter a positive task id."),
                     "malformed id is reported");
        tests.expect(text.contains("Error: task not found."),
                     "missing task is reported");
        tests.expect(text.contains(
                         "Error: task already has that value."),
                     "no-change error is reported");
        tests.expect(text.contains(
                         "Error: enter a status from 1 to 3."),
                     "invalid status is reported");
    }

    void testEofCancelsIncompleteAction(TestRunner& tests)
    {
        TaskManager manager;
        std::istringstream input{"2\nOnly a title\n"};
        std::ostringstream output;

        ConsoleApp app{manager, input, output};
        app.run();

        tests.expect(manager.tasks().empty(),
                     "EOF before final prompt cancels add");
        tests.expect(!output.str().contains("Added task"),
                     "cancelled add has no success message");
        tests.expect(!output.str().contains("Goodbye."),
                     "EOF does not pretend explicit exit was selected");
    }
} // namespace

int main()
{
    TestRunner tests;

    testExitAndEmptyList(tests);
    testAddAndList(tests);
    testAllMutations(tests);
    testInvalidInputAndDomainErrors(tests);
    testEofCancelsIncompleteAction(tests);

    return tests.finish();
}
