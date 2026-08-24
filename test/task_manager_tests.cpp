#include "task_manager.h"

#include <chrono>
#include <concepts>
#include <cstddef>
#include <iostream>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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
        TaskStatus status = TaskStatus::todo,
        std::chrono::milliseconds created = std::chrono::milliseconds{100},
        std::chrono::milliseconds updated = std::chrono::milliseconds{200})
    {
        return Task{
            id,
            std::move(title),
            std::move(description),
            status,
            std::chrono::system_clock::time_point{created},
            std::chrono::system_clock::time_point{updated}
        };
    }

    [[nodiscard]] bool sameTask(const Task& lhs, const Task& rhs)
    {
        return lhs.id == rhs.id
            && lhs.title == rhs.title
            && lhs.description == rhs.description
            && lhs.status == rhs.status
            && lhs.createdAt == rhs.createdAt
            && lhs.updatedAt == rhs.updatedAt;
    }

    [[nodiscard]] TaskManager makeManagerFromLegacyFixture(
        std::vector<Task> tasks)
    {
        TaskId maximumId{};
        for (const Task& task : tasks)
        {
            if (task.id > maximumId)
            {
                maximumId = task.id;
            }
        }

        const TaskId nextId = maximumId == std::numeric_limits<TaskId>::max()
            ? 0
            : maximumId + 1;
        return TaskManager{TaskManagerState{std::move(tasks), nextId}};
    }

    static_assert(std::same_as<
        decltype(std::declval<const TaskManager&>().tasks()),
        std::span<const Task>>);

    static_assert(std::same_as<
        decltype(std::declval<TaskManager&>().remove(TaskId{})),
        TaskMutationResult>);

    static_assert(std::same_as<
        decltype(std::declval<TaskManager&>().rename(
            TaskId{}, std::string{})),
        TaskMutationResult>);

    static_assert(std::same_as<
        decltype(std::declval<TaskManager&>().updateDescription(
            TaskId{}, std::string{})),
        TaskMutationResult>);

    static_assert(std::same_as<
        decltype(std::declval<TaskManager&>().updateStatus(
            TaskId{}, TaskStatus{})),
        TaskMutationResult>);

    static_assert(std::same_as<
        decltype(toString(TaskStatus{})),
        std::string_view>);

    static_assert(std::same_as<
        decltype(taskStatusFromString(std::string_view{})),
        std::optional<TaskStatus>>);

    static_assert(noexcept(toString(TaskStatus{})));
    static_assert(noexcept(taskStatusFromString(std::string_view{})));

    static_assert(std::same_as<
        decltype(std::declval<const TaskManager&>().snapshot()),
        TaskManagerState>);

    void testEmptyManager(TestRunner& runner)
    {
        TaskManager manager;

        runner.expect(manager.tasks().empty(),
                      "an empty constructor creates an empty manager");

        const auto added = manager.add("first", "description");
        runner.expect(added.has_value() && *added == 1,
                      "the first generated id is 1");
    }

    void testLoadedTasksAreOwnedAndPreserved(TestRunner& runner)
    {
        const Task first = makeTask(
            2,
            "first",
            "first description",
            TaskStatus::inProgress);
        const Task second = makeTask(
            7,
            "second",
            "second description",
            TaskStatus::done);

        std::vector<Task> source{first, second};
        const Task* sourceData = source.data();

        TaskManager manager = makeManagerFromLegacyFixture(source);
        const auto stored = manager.tasks();

        runner.expect(stored.size() == 2,
                      "constructor preserves the number of loaded tasks");
        runner.expect(stored.size() == 2 && sameTask(stored[0], first),
                      "constructor preserves the first loaded task");
        runner.expect(stored.size() == 2 && sameTask(stored[1], second),
                      "constructor preserves loaded task order");
        runner.expect(!stored.empty() && stored.data() != sourceData,
                      "manager owns storage separate from an lvalue source");

        source[0].title = "changed outside";
        source.clear();

        runner.expect(stored.size() == 2 && stored[0].title == "first",
                      "changes to the source vector do not affect the manager");
    }

    void testConstructionFromRvalue(TestRunner& runner)
    {
        std::vector<Task> source{
            makeTask(3, "moved first"),
            makeTask(4, "moved second")
        };

        TaskManager manager = makeManagerFromLegacyFixture(std::move(source));
        const auto stored = manager.tasks();

        runner.expect(stored.size() == 2,
                      "construction from an rvalue preserves task count");
        runner.expect(stored.size() == 2
                          && stored[0].id == 3
                          && stored[1].id == 4,
                      "construction from an rvalue preserves task values");
    }

    void testNextIdUsesMaximumLoadedId(TestRunner& runner)
    {
        TaskManager manager = makeManagerFromLegacyFixture(std::vector<Task>{
            makeTask(2, "two"),
            makeTask(7, "seven"),
            makeTask(5, "five")
        });

        const auto added = manager.add("new", "new description");
        const auto stored = manager.tasks();

        runner.expect(added.has_value() && *added == 8,
                      "new id is one greater than the maximum loaded id");
        runner.expect(stored.size() == 4,
                      "adding to loaded tasks grows storage exactly once");
        runner.expect(stored.size() == 4 && stored.back().id == 8,
                      "the new task is appended after loaded tasks");
        runner.expect(stored.size() == 4
                          && stored[0].id == 2
                          && stored[1].id == 7
                          && stored[2].id == 5,
                      "existing ids are not renumbered");
    }

    void testSuccessfulAdd(TestRunner& runner)
    {
        TaskManager manager;
        std::string title = "write tests";
        std::string description = "cover TaskManager::add";

        const auto added = manager.add(title, description);
        const auto stored = manager.tasks();

        runner.expect(added.has_value() && *added == 1,
                      "successful add returns the assigned id");
        runner.expect(stored.size() == 1,
                      "successful add stores exactly one task");
        runner.expect(stored.size() == 1 && stored[0].title == title,
                      "successful add preserves title");
        runner.expect(stored.size() == 1
                          && stored[0].description == description,
                      "successful add preserves description");
        runner.expect(stored.size() == 1
                          && stored[0].status == TaskStatus::todo,
                      "a new task starts with todo status");
        runner.expect(stored.size() == 1
                          && stored[0].createdAt == stored[0].updatedAt,
                      "creation uses the same instant for both timestamps");

        title = "changed caller title";
        description = "changed caller description";
        runner.expect(stored.size() == 1
                          && stored[0].title == "write tests"
                          && stored[0].description == "cover TaskManager::add",
                      "stored strings do not alias caller strings");
    }

    void testSequentialAdds(TestRunner& runner)
    {
        TaskManager manager;

        const auto first = manager.add("one", "");
        const auto second = manager.add("two", "second description");
        const auto stored = manager.tasks();

        runner.expect(first.has_value() && *first == 1,
                      "first sequential add receives id 1");
        runner.expect(second.has_value() && *second == 2,
                      "second sequential add receives id 2");
        runner.expect(stored.size() == 2
                          && stored[0].title == "one"
                          && stored[1].title == "two",
                      "sequential adds preserve insertion order");
        runner.expect(stored.size() == 2 && stored[0].description.empty(),
                      "an empty description is valid and is preserved");
    }

    void testEmptyTitleDoesNotMutateState(TestRunner& runner)
    {
        TaskManager manager;

        const auto rejected = manager.add("", "description");

        runner.expect(!rejected.has_value(),
                      "an empty title is rejected");
        runner.expect(!rejected.has_value()
                          && rejected.error() == TaskError::emptyTitle,
                      "an empty title reports emptyTitle");
        runner.expect(manager.tasks().empty(),
                      "a rejected add does not append a task");

        const auto accepted = manager.add("valid", "description");
        runner.expect(accepted.has_value() && *accepted == 1,
                      "a rejected add does not consume an id");
    }

    void testIdAlreadyExhausted(TestRunner& runner)
    {
        const Task existing = makeTask(
            std::numeric_limits<TaskId>::max(),
            "last possible id");
        TaskManager manager = makeManagerFromLegacyFixture(
            std::vector<Task>{existing});

        const auto rejected = manager.add("cannot be added", "");
        const auto stored = manager.tasks();

        runner.expect(!rejected.has_value(),
                      "add fails when no id remains");
        runner.expect(!rejected.has_value()
                          && rejected.error() == TaskError::idOverflow,
                      "id exhaustion reports idOverflow");
        runner.expect(stored.size() == 1 && sameTask(stored[0], existing),
                      "id exhaustion leaves existing tasks unchanged");
    }

    void testLastPossibleId(TestRunner& runner)
    {
        constexpr TaskId maximum = std::numeric_limits<TaskId>::max();
        TaskManager manager = makeManagerFromLegacyFixture(std::vector<Task>{
            makeTask(maximum - 1, "before maximum")
        });

        const auto lastSuccess = manager.add("maximum", "");
        const auto afterSuccess = manager.tasks();

        runner.expect(lastSuccess.has_value() && *lastSuccess == maximum,
                      "the maximum TaskId can be assigned once");
        runner.expect(afterSuccess.size() == 2
                          && afterSuccess.back().id == maximum,
                      "the task with the maximum id is stored");

        const auto rejected = manager.add("one too many", "");
        const auto afterFailure = manager.tasks();

        runner.expect(!rejected.has_value()
                          && rejected.error() == TaskError::idOverflow,
                      "the add after maximum id is rejected");
        runner.expect(afterFailure.size() == 2,
                      "overflow after the last id does not mutate storage");
    }

    void testRemoveRejectsInvalidAndMissingIds(TestRunner& runner)
    {
        const Task original = makeTask(4, "keep me", "unchanged");
        TaskManager manager = makeManagerFromLegacyFixture(
            std::vector<Task>{original});

        const auto invalid = manager.remove(0);
        runner.expect(!invalid.has_value()
                          && invalid.error() == TaskError::invalidId,
                      "remove rejects id 0 with invalidId");
        runner.expect(manager.tasks().size() == 1
                          && sameTask(manager.tasks()[0], original),
                      "invalid id does not mutate tasks");

        const auto missing = manager.remove(999);
        runner.expect(!missing.has_value()
                          && missing.error() == TaskError::missingTask,
                      "remove reports missingTask for an unknown id");
        runner.expect(manager.tasks().size() == 1
                          && sameTask(manager.tasks()[0], original),
                      "missing id does not mutate tasks");
    }

    void testRemoveFromMiddle(TestRunner& runner)
    {
        const Task first = makeTask(10, "first", "first description");
        const Task middle = makeTask(20, "middle", "middle description");
        const Task last = makeTask(30, "last", "last description");
        TaskManager manager = makeManagerFromLegacyFixture(
            std::vector<Task>{first, middle, last});

        const auto removed = manager.remove(20);
        const auto stored = manager.tasks();

        runner.expect(removed.has_value(),
                      "remove succeeds for an existing id");
        runner.expect(stored.size() == 2,
                      "successful remove erases exactly one task");
        runner.expect(stored.size() == 2
                          && sameTask(stored[0], first)
                          && sameTask(stored[1], last),
                      "remove preserves remaining task order and values");

        const auto repeated = manager.remove(20);
        runner.expect(!repeated.has_value()
                          && repeated.error() == TaskError::missingTask,
                      "removing the same id twice reports missingTask");
        runner.expect(manager.tasks().size() == 2,
                      "repeated remove does not mutate tasks");
    }

    void testRemoveFirstAndLastTasks(TestRunner& runner)
    {
        TaskManager manager = makeManagerFromLegacyFixture(std::vector<Task>{
            makeTask(1, "first"),
            makeTask(2, "middle"),
            makeTask(3, "last")
        });

        const auto removedFirst = manager.remove(1);
        runner.expect(removedFirst.has_value(),
                      "remove can erase the first task");
        runner.expect(manager.tasks().size() == 2
                          && manager.tasks()[0].id == 2
                          && manager.tasks()[1].id == 3,
                      "erasing the first task shifts remaining tasks correctly");

        const auto removedLast = manager.remove(3);
        runner.expect(removedLast.has_value(),
                      "remove can erase the last task");
        runner.expect(manager.tasks().size() == 1
                          && manager.tasks()[0].id == 2,
                      "only the middle task remains after boundary removals");
    }

    void testRemoveDoesNotReuseIds(TestRunner& runner)
    {
        TaskManager manager;

        const auto first = manager.add("first", "");
        const auto second = manager.add("second", "");
        const auto removed = manager.remove(2);
        const auto third = manager.add("third", "");
        const auto stored = manager.tasks();

        runner.expect(first.has_value() && *first == 1
                          && second.has_value() && *second == 2,
                      "setup assigns sequential ids before removal");
        runner.expect(removed.has_value(),
                      "setup removes the second task");
        runner.expect(third.has_value() && *third == 3,
                      "a removed id is not reused");
        runner.expect(stored.size() == 2
                          && stored[0].id == 1
                          && stored[1].id == 3,
                      "storage contains stable ids after remove and add");
    }

    void testRemovingMaximumIdDoesNotResetExhaustion(TestRunner& runner)
    {
        constexpr TaskId maximum = std::numeric_limits<TaskId>::max();
        TaskManager manager = makeManagerFromLegacyFixture(std::vector<Task>{
            makeTask(maximum, "maximum")
        });

        const auto removed = manager.remove(maximum);
        runner.expect(removed.has_value() && manager.tasks().empty(),
                      "the task with maximum id can be removed");

        const auto added = manager.add("must not reuse maximum", "");
        runner.expect(!added.has_value()
                          && added.error() == TaskError::idOverflow,
                      "removing maximum id does not reopen the id sequence");
        runner.expect(manager.tasks().empty(),
                      "failed add after exhaustion leaves storage empty");
    }

    void testRenameValidation(TestRunner& runner)
    {
        const Task original = makeTask(
            4,
            "original",
            "description",
            TaskStatus::inProgress);
        TaskManager manager = makeManagerFromLegacyFixture(
            std::vector<Task>{original});

        const auto invalid = manager.rename(0, "");
        runner.expect(!invalid.has_value()
                          && invalid.error() == TaskError::invalidId,
                      "rename checks invalid id before empty title");
        runner.expect(manager.tasks().size() == 1
                          && sameTask(manager.tasks()[0], original),
                      "invalid rename id does not mutate the task");

        const auto emptyTitle = manager.rename(4, "");
        runner.expect(!emptyTitle.has_value()
                          && emptyTitle.error() == TaskError::emptyTitle,
                      "rename rejects an empty title");
        runner.expect(manager.tasks().size() == 1
                          && sameTask(manager.tasks()[0], original),
                      "empty rename title does not mutate the task");

        const auto missing = manager.rename(999, "new title");
        runner.expect(!missing.has_value()
                          && missing.error() == TaskError::missingTask,
                      "rename reports missingTask for an unknown id");
        runner.expect(manager.tasks().size() == 1
                          && sameTask(manager.tasks()[0], original),
                      "missing rename target does not mutate existing tasks");
    }

    void testRenameNoChange(TestRunner& runner)
    {
        const Task original = makeTask(
            9,
            "same title",
            "description",
            TaskStatus::done);
        TaskManager manager = makeManagerFromLegacyFixture(
            std::vector<Task>{original});

        const auto result = manager.rename(9, "same title");

        runner.expect(!result.has_value()
                          && result.error() == TaskError::noChange,
                      "rename reports noChange for an identical title");
        runner.expect(manager.tasks().size() == 1
                          && sameTask(manager.tasks()[0], original),
                      "noChange preserves every field including updatedAt");
    }

    void testSuccessfulRename(TestRunner& runner)
    {
        const Task untouched = makeTask(
            11,
            "untouched",
            "first description",
            TaskStatus::todo);
        const Task target = makeTask(
            12,
            "old title",
            "target description",
            TaskStatus::done,
            std::chrono::milliseconds{300},
            std::chrono::milliseconds{400});
        TaskManager manager = makeManagerFromLegacyFixture(
            std::vector<Task>{untouched, target});
        std::string newTitle = "new title";

        const auto result = manager.rename(12, newTitle);
        const auto stored = manager.tasks();

        runner.expect(result.has_value(),
                      "rename succeeds for an existing task");
        runner.expect(stored.size() == 2
                          && stored[0].id == 11
                          && stored[1].id == 12,
                      "rename preserves task count and order");
        runner.expect(stored.size() == 2 && sameTask(stored[0], untouched),
                      "rename does not modify another task");
        runner.expect(stored.size() == 2
                          && stored[1].title == "new title",
                      "rename stores the new title");
        runner.expect(stored.size() == 2
                          && stored[1].id == target.id
                          && stored[1].description == target.description
                          && stored[1].status == target.status
                          && stored[1].createdAt == target.createdAt,
                      "rename preserves all target fields except title and updatedAt");
        runner.expect(stored.size() == 2
                          && stored[1].updatedAt != target.updatedAt,
                      "successful rename updates updatedAt");

        newTitle = "changed by caller";
        runner.expect(stored.size() == 2
                          && stored[1].title == "new title",
                      "renamed title does not alias the caller string");
    }

    void testRenameDoesNotAffectNextId(TestRunner& runner)
    {
        TaskManager manager = makeManagerFromLegacyFixture(
            std::vector<Task>{makeTask(5, "old")});

        const auto renamed = manager.rename(5, "new");
        const auto added = manager.add("added", "");

        runner.expect(renamed.has_value(),
                      "rename succeeds before checking next id");
        runner.expect(added.has_value() && *added == 6,
                      "rename does not consume or reset the next id");
    }

    void testUpdateDescriptionValidation(TestRunner& runner)
    {
        const Task original = makeTask(
            4,
            "title",
            "original description",
            TaskStatus::inProgress);
        TaskManager manager = makeManagerFromLegacyFixture(
            std::vector<Task>{original});

        const auto invalid = manager.updateDescription(0, "new description");
        runner.expect(!invalid.has_value()
                          && invalid.error() == TaskError::invalidId,
                      "updateDescription rejects id 0");
        runner.expect(manager.tasks().size() == 1
                          && sameTask(manager.tasks()[0], original),
                      "invalid description update does not mutate the task");

        const auto missing = manager.updateDescription(999, "new description");
        runner.expect(!missing.has_value()
                          && missing.error() == TaskError::missingTask,
                      "updateDescription reports missingTask for an unknown id");
        runner.expect(manager.tasks().size() == 1
                          && sameTask(manager.tasks()[0], original),
                      "missing description target does not mutate existing tasks");
    }

    void testUpdateDescriptionNoChange(TestRunner& runner)
    {
        const Task original = makeTask(
            7,
            "title",
            "same description",
            TaskStatus::done);
        TaskManager manager = makeManagerFromLegacyFixture(
            std::vector<Task>{original});

        const auto result = manager.updateDescription(7, "same description");

        runner.expect(!result.has_value()
                          && result.error() == TaskError::noChange,
                      "identical description reports noChange");
        runner.expect(manager.tasks().size() == 1
                          && sameTask(manager.tasks()[0], original),
                      "description noChange preserves every task field");
    }

    void testSuccessfulDescriptionUpdate(TestRunner& runner)
    {
        const Task untouched = makeTask(
            10,
            "untouched",
            "first description",
            TaskStatus::todo);
        const Task target = makeTask(
            11,
            "target title",
            "old description",
            TaskStatus::done,
            std::chrono::milliseconds{500},
            std::chrono::milliseconds{600});
        TaskManager manager = makeManagerFromLegacyFixture(
            std::vector<Task>{untouched, target});
        std::string newDescription = "new description";

        const auto result = manager.updateDescription(11, newDescription);
        const auto stored = manager.tasks();

        runner.expect(result.has_value(),
                      "description update succeeds for an existing task");
        runner.expect(stored.size() == 2
                          && stored[0].id == 10
                          && stored[1].id == 11,
                      "description update preserves task count and order");
        runner.expect(stored.size() == 2 && sameTask(stored[0], untouched),
                      "description update does not modify another task");
        runner.expect(stored.size() == 2
                          && stored[1].description == "new description",
                      "description update stores the new description");
        runner.expect(stored.size() == 2
                          && stored[1].id == target.id
                          && stored[1].title == target.title
                          && stored[1].status == target.status
                          && stored[1].createdAt == target.createdAt,
                      "description update preserves all other target fields");
        runner.expect(stored.size() == 2
                          && stored[1].updatedAt != target.updatedAt,
                      "successful description update changes updatedAt");

        newDescription = "changed by caller";
        runner.expect(stored.size() == 2
                          && stored[1].description == "new description",
                      "stored description does not alias the caller string");
    }

    void testDescriptionCanBeCleared(TestRunner& runner)
    {
        const Task original = makeTask(
            20,
            "title",
            "description to remove",
            TaskStatus::inProgress,
            std::chrono::milliseconds{700},
            std::chrono::milliseconds{800});
        TaskManager manager = makeManagerFromLegacyFixture(
            std::vector<Task>{original});

        const auto result = manager.updateDescription(20, "");
        const auto stored = manager.tasks();

        runner.expect(result.has_value(),
                      "an existing description can be cleared");
        runner.expect(stored.size() == 1 && stored[0].description.empty(),
                      "clearing stores an empty description");
        runner.expect(stored.size() == 1
                          && stored[0].title == original.title
                          && stored[0].status == original.status
                          && stored[0].createdAt == original.createdAt
                          && stored[0].updatedAt != original.updatedAt,
                      "clearing description changes only description and updatedAt");
    }

    void testDescriptionUpdateDoesNotAffectNextId(TestRunner& runner)
    {
        TaskManager manager = makeManagerFromLegacyFixture(
            std::vector<Task>{makeTask(30, "title", "old")});

        const auto updated = manager.updateDescription(30, "new");
        const auto added = manager.add("added", "");

        runner.expect(updated.has_value(),
                      "description update succeeds before checking next id");
        runner.expect(added.has_value() && *added == 31,
                      "description update does not consume or reset the next id");
    }

    void testUpdateStatusValidation(TestRunner& runner)
    {
        const Task original = makeTask(
            4,
            "title",
            "description",
            TaskStatus::todo);
        TaskManager manager = makeManagerFromLegacyFixture(
            std::vector<Task>{original});

        const auto invalid = manager.updateStatus(0, TaskStatus::done);
        runner.expect(!invalid.has_value()
                          && invalid.error() == TaskError::invalidId,
                      "updateStatus rejects id 0");
        runner.expect(manager.tasks().size() == 1
                          && sameTask(manager.tasks()[0], original),
                      "invalid status update does not mutate the task");

        const auto missing = manager.updateStatus(999, TaskStatus::done);
        runner.expect(!missing.has_value()
                          && missing.error() == TaskError::missingTask,
                      "updateStatus reports missingTask for an unknown id");
        runner.expect(manager.tasks().size() == 1
                          && sameTask(manager.tasks()[0], original),
                      "missing status target does not mutate existing tasks");
    }

    void testUpdateStatusNoChange(TestRunner& runner)
    {
        const Task original = makeTask(
            7,
            "title",
            "description",
            TaskStatus::inProgress);
        TaskManager manager = makeManagerFromLegacyFixture(
            std::vector<Task>{original});

        const auto result = manager.updateStatus(7, TaskStatus::inProgress);

        runner.expect(!result.has_value()
                          && result.error() == TaskError::noChange,
                      "identical status reports noChange");
        runner.expect(manager.tasks().size() == 1
                          && sameTask(manager.tasks()[0], original),
                      "status noChange preserves every task field");
    }

    void testSuccessfulStatusUpdate(TestRunner& runner)
    {
        const Task untouched = makeTask(
            10,
            "untouched",
            "first description",
            TaskStatus::done);
        const Task target = makeTask(
            11,
            "target title",
            "target description",
            TaskStatus::todo,
            std::chrono::milliseconds{900},
            std::chrono::milliseconds{1000});
        TaskManager manager = makeManagerFromLegacyFixture(
            std::vector<Task>{untouched, target});

        const auto result = manager.updateStatus(11, TaskStatus::inProgress);
        const auto stored = manager.tasks();

        runner.expect(result.has_value(),
                      "status update succeeds for an existing task");
        runner.expect(stored.size() == 2
                          && stored[0].id == 10
                          && stored[1].id == 11,
                      "status update preserves task count and order");
        runner.expect(stored.size() == 2 && sameTask(stored[0], untouched),
                      "status update does not modify another task");
        runner.expect(stored.size() == 2
                          && stored[1].status == TaskStatus::inProgress,
                      "status update stores the requested status");
        runner.expect(stored.size() == 2
                          && stored[1].id == target.id
                          && stored[1].title == target.title
                          && stored[1].description == target.description
                          && stored[1].createdAt == target.createdAt,
                      "status update preserves all other target fields");
        runner.expect(stored.size() == 2
                          && stored[1].updatedAt != target.updatedAt,
                      "successful status update changes updatedAt");
    }

    void testDoneTaskCanReturnToTodo(TestRunner& runner)
    {
        const Task original = makeTask(
            20,
            "return to work",
            "description",
            TaskStatus::done,
            std::chrono::milliseconds{1100},
            std::chrono::milliseconds{1200});
        TaskManager manager = makeManagerFromLegacyFixture(
            std::vector<Task>{original});

        const auto result = manager.updateStatus(20, TaskStatus::todo);
        const auto stored = manager.tasks();

        runner.expect(result.has_value(),
                      "done task can transition back to todo");
        runner.expect(stored.size() == 1
                          && stored[0].status == TaskStatus::todo,
                      "reverse transition stores todo status");
        runner.expect(stored.size() == 1
                          && stored[0].title == original.title
                          && stored[0].description == original.description
                          && stored[0].createdAt == original.createdAt
                          && stored[0].updatedAt != original.updatedAt,
                      "reverse transition changes only status and updatedAt");
    }

    void testStatusUpdateDoesNotAffectNextId(TestRunner& runner)
    {
        TaskManager manager = makeManagerFromLegacyFixture(std::vector<Task>{
            makeTask(40, "title", "", TaskStatus::todo)
        });

        const auto updated = manager.updateStatus(40, TaskStatus::done);
        const auto added = manager.add("added", "");

        runner.expect(updated.has_value(),
                      "status update succeeds before checking next id");
        runner.expect(added.has_value() && *added == 41,
                      "status update does not consume or reset the next id");
    }

    void testTaskStatusToString(TestRunner& runner)
    {
        runner.expect(toString(TaskStatus::todo) == "todo",
                      "todo converts to its stable text value");
        runner.expect(toString(TaskStatus::inProgress) == "in-progress",
                      "inProgress converts to its stable text value");
        runner.expect(toString(TaskStatus::done) == "done",
                      "done converts to its stable text value");
        runner.expect(toString(static_cast<TaskStatus>(255)) == "unknown",
                      "unknown enum value converts to fallback text");
    }

    void testTaskStatusFromString(TestRunner& runner)
    {
        const auto todo = taskStatusFromString("todo");
        const auto inProgress = taskStatusFromString("in-progress");
        const auto done = taskStatusFromString("done");

        runner.expect(todo.has_value() && *todo == TaskStatus::todo,
                      "todo text converts to todo status");
        runner.expect(inProgress.has_value()
                          && *inProgress == TaskStatus::inProgress,
                      "in-progress text converts to inProgress status");
        runner.expect(done.has_value() && *done == TaskStatus::done,
                      "done text converts to done status");
        runner.expect(!taskStatusFromString("unknown").has_value(),
                      "unknown status text is rejected");
        runner.expect(!taskStatusFromString("").has_value(),
                      "empty status text is rejected");
        runner.expect(!taskStatusFromString("Done").has_value(),
                      "status parsing is case-sensitive");
    }

    void testTaskStatusRoundTrip(TestRunner& runner)
    {
        const auto todo = taskStatusFromString(toString(TaskStatus::todo));
        const auto inProgress = taskStatusFromString(
            toString(TaskStatus::inProgress));
        const auto done = taskStatusFromString(toString(TaskStatus::done));

        runner.expect(todo.has_value() && *todo == TaskStatus::todo,
                      "todo survives enum-text-enum round trip");
        runner.expect(inProgress.has_value()
                          && *inProgress == TaskStatus::inProgress,
                      "inProgress survives enum-text-enum round trip");
        runner.expect(done.has_value() && *done == TaskStatus::done,
                      "done survives enum-text-enum round trip");
    }

    void testSnapshotFromCalculatedState(TestRunner& runner)
    {
        TaskManager manager = makeManagerFromLegacyFixture(std::vector<Task>{
            makeTask(2, "two"),
            makeTask(7, "seven"),
            makeTask(5, "five")
        });

        auto state = manager.snapshot();
        const auto stored = manager.tasks();

        runner.expect(state.tasks.size() == 3
                          && state.tasks[0].id == 2
                          && state.tasks[1].id == 7
                          && state.tasks[2].id == 5,
                      "snapshot preserves task values and order");
        runner.expect(state.nextId == 8,
                      "snapshot preserves the calculated next id");
        runner.expect(!state.tasks.empty()
                          && !stored.empty()
                          && state.tasks.data() != stored.data(),
                      "snapshot owns a separate task vector");

        state.tasks[0].title = "changed snapshot";
        state.tasks.clear();
        state.nextId = 999;

        runner.expect(stored.size() == 3
                          && stored[0].title == "two",
                      "mutating a snapshot does not mutate the manager");
    }

    void testSnapshotPreservesDeletedIdHistory(TestRunner& runner)
    {
        TaskManager manager;

        const auto first = manager.add("one", "");
        const auto second = manager.add("two", "");
        const auto third = manager.add("three", "");
        runner.expect(first.has_value() && *first == 1
                          && second.has_value() && *second == 2
                          && third.has_value() && *third == 3,
                      "snapshot history setup assigns ids 1, 2 and 3");

        const auto removed = manager.remove(3);
        runner.expect(removed.has_value(),
                      "snapshot history setup removes the last assigned id");

        auto state = manager.snapshot();
        runner.expect(state.tasks.size() == 2
                          && state.tasks[0].id == 1
                          && state.tasks[1].id == 2,
                      "snapshot excludes the removed task");
        runner.expect(state.nextId == 4,
                      "snapshot keeps next id after deleting the previous maximum");

        TaskManager restored{std::move(state)};
        const auto addedAfterRestart = restored.add("four", "");
        runner.expect(addedAfterRestart.has_value()
                          && *addedAfterRestart == 4,
                      "restored manager does not reuse deleted id 3");
        runner.expect(restored.tasks().size() == 3
                          && restored.tasks()[0].id == 1
                          && restored.tasks()[1].id == 2
                          && restored.tasks()[2].id == 4,
                      "restored task order contains stable ids 1, 2 and 4");
    }

    void testExplicitRestoredNextId(TestRunner& runner)
    {
        TaskManagerState state{
            std::vector<Task>{
                makeTask(1, "one"),
                makeTask(2, "two")
            },
            10
        };
        TaskManager manager{std::move(state)};

        runner.expect(manager.tasks().size() == 2
                          && manager.tasks()[0].id == 1
                          && manager.tasks()[1].id == 2,
                      "state constructor restores task values");

        const auto added = manager.add("ten", "");
        runner.expect(added.has_value() && *added == 10,
                      "state constructor uses persisted next id without recalculation");
        runner.expect(manager.snapshot().nextId == 11,
                      "restored next id advances after a successful add");
    }

    void testExhaustedIdStateSurvivesRestore(TestRunner& runner)
    {
        TaskManager manager{TaskManagerState{
            std::vector<Task>{},
            0
        }};

        const auto added = manager.add("cannot be added", "");
        runner.expect(!added.has_value()
                          && added.error() == TaskError::idOverflow,
                      "restored next id 0 remains exhausted");
        runner.expect(manager.snapshot().nextId == 0,
                      "snapshot preserves exhausted id state");
    }
}

int main()
{
    TestRunner runner;

    testEmptyManager(runner);
    testLoadedTasksAreOwnedAndPreserved(runner);
    testConstructionFromRvalue(runner);
    testNextIdUsesMaximumLoadedId(runner);
    testSuccessfulAdd(runner);
    testSequentialAdds(runner);
    testEmptyTitleDoesNotMutateState(runner);
    testIdAlreadyExhausted(runner);
    testLastPossibleId(runner);
    testRemoveRejectsInvalidAndMissingIds(runner);
    testRemoveFromMiddle(runner);
    testRemoveFirstAndLastTasks(runner);
    testRemoveDoesNotReuseIds(runner);
    testRemovingMaximumIdDoesNotResetExhaustion(runner);
    testRenameValidation(runner);
    testRenameNoChange(runner);
    testSuccessfulRename(runner);
    testRenameDoesNotAffectNextId(runner);
    testUpdateDescriptionValidation(runner);
    testUpdateDescriptionNoChange(runner);
    testSuccessfulDescriptionUpdate(runner);
    testDescriptionCanBeCleared(runner);
    testDescriptionUpdateDoesNotAffectNextId(runner);
    testUpdateStatusValidation(runner);
    testUpdateStatusNoChange(runner);
    testSuccessfulStatusUpdate(runner);
    testDoneTaskCanReturnToTodo(runner);
    testStatusUpdateDoesNotAffectNextId(runner);
    testTaskStatusToString(runner);
    testTaskStatusFromString(runner);
    testTaskStatusRoundTrip(runner);
    testSnapshotFromCalculatedState(runner);
    testSnapshotPreservesDeletedIdHistory(runner);
    testExplicitRestoredNextId(runner);
    testExhaustedIdStateSurvivesRestore(runner);

    return runner.finish();
}
