#include "json_task_storage.h"

#include <chrono>
#include <concepts>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
    namespace fs = std::filesystem;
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
        std::string description,
        TaskStatus status,
        std::int64_t createdAtMilliseconds,
        std::int64_t updatedAtMilliseconds)
    {
        return Task{
            id,
            std::move(title),
            std::move(description),
            status,
            std::chrono::system_clock::time_point{
                std::chrono::milliseconds{createdAtMilliseconds}},
            std::chrono::system_clock::time_point{
                std::chrono::milliseconds{updatedAtMilliseconds}}
        };
    }

    [[nodiscard]] std::string readAll(const fs::path& path)
    {
        std::ifstream input{path, std::ios::binary};
        return std::string{
            std::istreambuf_iterator<char>{input},
            std::istreambuf_iterator<char>{}
        };
    }

    void writeAll(const fs::path& path, std::string_view text)
    {
        std::ofstream output{path, std::ios::binary | std::ios::trunc};
        output.write(text.data(), static_cast<std::streamsize>(text.size()));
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

    void removeFile(const fs::path& path) noexcept
    {
        std::error_code ignored;
        static_cast<void>(fs::remove(path, ignored));
    }

    static_assert(std::same_as<
        decltype(std::declval<const JsonTaskStorage&>().save(
            std::declval<const TaskManagerState&>())),
        SaveStateResult>);

    static_assert(std::same_as<
        decltype(std::declval<const JsonTaskStorage&>().load()),
        LoadStateResult>);

    void testEmptyState(TestRunner& runner, const fs::path& root)
    {
        const fs::path path = root / "empty-state.json";
        removeFile(path);
        const JsonTaskStorage storage{path};
        const TaskManagerState state{};

        const auto saved = storage.save(state);

        runner.expect(saved.has_value(),
                      "saving an empty state succeeds");
        runner.expect(fs::exists(path),
                      "saving creates the storage file");
        runner.expect(
            readAll(path)
                == "{\n"
                   "  \"version\": 1,\n"
                   "  \"nextId\": 1,\n"
                   "  \"tasks\": [\n"
                   "  ]\n"
                   "}\n",
            "empty state has the exact JSON v1 representation");
    }

    void testPopulatedState(TestRunner& runner, const fs::path& root)
    {
        const fs::path path = root / "populated-state.json";
        removeFile(path);
        const JsonTaskStorage storage{path};
        const TaskManagerState state{
            std::vector<Task>{
                makeTask(2, "first", "description", TaskStatus::todo,
                         1000, 2000),
                makeTask(7, "second", "", TaskStatus::done,
                         -500, 3000)
            },
            9
        };

        const auto saved = storage.save(state);
        const std::string content = readAll(path);

        runner.expect(saved.has_value(),
                      "saving a populated state succeeds");
        runner.expect(
            content
                == "{\n"
                   "  \"version\": 1,\n"
                   "  \"nextId\": 9,\n"
                   "  \"tasks\": [\n"
                   "    {\n"
                   "      \"id\": 2,\n"
                   "      \"title\": \"first\",\n"
                   "      \"description\": \"description\",\n"
                   "      \"status\": \"todo\",\n"
                   "      \"createdAtUnixMs\": 1000,\n"
                   "      \"updatedAtUnixMs\": 2000\n"
                   "    },\n"
                   "    {\n"
                   "      \"id\": 7,\n"
                   "      \"title\": \"second\",\n"
                   "      \"description\": \"\",\n"
                   "      \"status\": \"done\",\n"
                   "      \"createdAtUnixMs\": -500,\n"
                   "      \"updatedAtUnixMs\": 3000\n"
                   "    }\n"
                   "  ]\n"
                   "}\n",
            "populated state writes every field, comma and timestamp exactly");
        runner.expect(content.find("},\n  ]") == std::string::npos,
                      "the final task has no trailing comma");
    }

    void testStringEscaping(TestRunner& runner, const fs::path& root)
    {
        const fs::path path = root / "escaped-state.json";
        removeFile(path);
        const JsonTaskStorage storage{path};
        std::string description = "Русский";
        description.push_back('\x01');
        const TaskManagerState state{
            std::vector<Task>{
                makeTask(
                    1,
                    "quote\" slash\\ newline\n tab\t",
                    std::move(description),
                    TaskStatus::inProgress,
                    0,
                    0)
            },
            2
        };

        const auto saved = storage.save(state);
        const std::string content = readAll(path);

        runner.expect(saved.has_value(),
                      "saving escaped strings succeeds");
        runner.expect(
            content.find(
                "\"title\": \"quote\\\" slash\\\\ newline\\n tab\\t\"")
                != std::string::npos,
            "quotes, backslashes, newlines and tabs are escaped");
        runner.expect(content.find("Русский\\u0001") != std::string::npos,
                      "UTF-8 is preserved and other control bytes use unicode escape");
        runner.expect(content.find("\"status\": \"in-progress\"")
                          != std::string::npos,
                      "status uses its stable text representation");
    }

    void testExistingFileIsTruncated(TestRunner& runner, const fs::path& root)
    {
        const fs::path path = root / "truncated-state.json";
        {
            std::ofstream previous{path, std::ios::binary | std::ios::trunc};
            previous << "old bytes that must not remain after the JSON object";
        }

        const JsonTaskStorage storage{path};
        const auto saved = storage.save(TaskManagerState{});
        const std::string content = readAll(path);

        runner.expect(saved.has_value(),
                      "saving over an existing file succeeds");
        runner.expect(content.find("old bytes") == std::string::npos
                          && content.ends_with("}\n"),
                      "trunc mode removes all previous file contents");
    }

    void testOpenFailure(TestRunner& runner, const fs::path& root)
    {
        const JsonTaskStorage storage{root};

        const auto saved = storage.save(TaskManagerState{});

        runner.expect(!saved.has_value(),
                      "saving to a directory path fails");
        runner.expect(!saved.has_value()
                          && saved.error().code == StorageError::writeFailed,
                      "open failure reports writeFailed");
        runner.expect(!saved.has_value() && !saved.error().message.empty(),
                      "open failure contains a useful message");
    }

    void testMissingFileLoadsDefaultState(TestRunner& runner,
                                          const fs::path& root)
    {
        const fs::path path = root / "missing-state.json";
        removeFile(path);
        const JsonTaskStorage storage{path};

        const auto loaded = storage.load();

        runner.expect(loaded.has_value(),
                      "a missing storage file loads successfully");
        runner.expect(loaded.has_value()
                          && loaded->tasks.empty()
                          && loaded->nextId == 1,
                      "a missing storage file produces the default state");
        runner.expect(!fs::exists(path),
                      "loading a missing file does not create it");
    }

    void testPopulatedStateRoundTrip(TestRunner& runner,
                                     const fs::path& root)
    {
        const fs::path path = root / "round-trip-state.json";
        removeFile(path);
        const JsonTaskStorage storage{path};
        std::string description = "Русский";
        description.push_back('\x01');
        const TaskManagerState original{
            std::vector<Task>{
                makeTask(2,
                         "quote\" slash\\ newline\n tab\t",
                         std::move(description),
                         TaskStatus::inProgress,
                         -500,
                         3000),
                makeTask(7,
                         "second",
                         "",
                         TaskStatus::done,
                         4000,
                         4000)
            },
            8
        };

        const auto saved = storage.save(original);
        const auto loaded = storage.load();

        runner.expect(saved.has_value() && loaded.has_value(),
                      "a populated state survives save then load");
        runner.expect(loaded.has_value()
                          && loaded->nextId == original.nextId
                          && loaded->tasks.size() == original.tasks.size(),
                      "round trip preserves state size and nextId");

        if (loaded.has_value()
            && loaded->tasks.size() == original.tasks.size())
        {
            runner.expect(sameTask(loaded->tasks[0], original.tasks[0])
                              && sameTask(loaded->tasks[1], original.tasks[1]),
                          "round trip preserves every task field");
        }
    }

    void testUnicodeEscapesLoad(TestRunner& runner,
                                const fs::path& root)
    {
        const fs::path path = root / "unicode-escapes-state.json";
        writeAll(
            path,
            R"json({
  "version": 1,
  "nextId": 2,
  "tasks": [
    {
      "id": 1,
      "title": "\u041F",
      "description": "\uD83D\uDE00",
      "status": "todo",
      "createdAtUnixMs": 0,
      "updatedAtUnixMs": 0
    }
  ]
}
)json");
        const JsonTaskStorage storage{path};

        const auto loaded = storage.load();

        runner.expect(loaded.has_value()
                          && loaded->tasks.size() == 1
                          && loaded->tasks[0].title == "П"
                          && loaded->tasks[0].description == "😀",
                      "unicode escapes and surrogate pairs decode to UTF-8");
    }

    void testLoadFailuresArePreserved(TestRunner& runner,
                                      const fs::path& root)
    {
        const fs::path emptyPath = root / "empty-input.json";
        writeAll(emptyPath, "");
        const auto malformed = JsonTaskStorage{emptyPath}.load();

        runner.expect(!malformed.has_value()
                          && malformed.error().code
                              == StorageError::malformedJson,
                      "an empty existing file reports malformedJson");

        const fs::path versionPath = root / "unsupported-version.json";
        writeAll(
            versionPath,
            R"json({"version":2,"nextId":1,"tasks":[]})json");
        const auto unsupported = JsonTaskStorage{versionPath}.load();

        runner.expect(!unsupported.has_value()
                          && unsupported.error().code
                              == StorageError::unsupportedVersion,
                      "an unsupported version keeps its specific error");

        const fs::path invalidPath = root / "invalid-state.json";
        writeAll(
            invalidPath,
            R"json({"version":1,"nextId":2,"tasks":[{"id":0,"title":"bad","description":"","status":"todo","createdAtUnixMs":0,"updatedAtUnixMs":0}]})json");
        const auto invalid = JsonTaskStorage{invalidPath}.load();

        runner.expect(!invalid.has_value()
                          && invalid.error().code
                              == StorageError::invalidState
                          && invalid.error().message
                              == "task id must not be zero",
                      "state validation failure keeps its exact error");
    }

    void testJsonLeadingZeroIsRejected(TestRunner& runner,
                                       const fs::path& root)
    {
        const fs::path path = root / "leading-zero.json";
        writeAll(
            path,
            R"json({"version":01,"nextId":1,"tasks":[]})json");
        const auto loaded = JsonTaskStorage{path}.load();

        runner.expect(!loaded.has_value()
                          && loaded.error().code
                              == StorageError::malformedJson,
                      "JSON integers reject a leading zero");
    }

    void testInvalidStateDoesNotTruncateFile(TestRunner& runner,
                                             const fs::path& root)
    {
        const fs::path path = root / "preserved-on-invalid-save.json";
        constexpr std::string_view previousContent =
            "previous valid bytes must remain";
        writeAll(path, previousContent);
        const JsonTaskStorage storage{path};
        const TaskManagerState invalidState{
            std::vector<Task>{
                makeTask(0,
                         "invalid",
                         "",
                         TaskStatus::todo,
                         0,
                         0)
            },
            1
        };

        const auto saved = storage.save(invalidState);

        runner.expect(!saved.has_value()
                          && saved.error().code
                              == StorageError::invalidState,
                      "saving an invalid state reports invalidState");
        runner.expect(readAll(path) == previousContent,
                      "invalid state is rejected before truncating the file");
    }
}

int main()
{
    TestRunner runner;
    const fs::path root = fs::current_path()
        / "task-tracker-storage-test-files";
    std::error_code directoryError;
    static_cast<void>(fs::create_directories(root, directoryError));

    runner.expect(!directoryError,
                  "storage test directory is available");

    if (!directoryError)
    {
        testEmptyState(runner, root);
        testPopulatedState(runner, root);
        testStringEscaping(runner, root);
        testExistingFileIsTruncated(runner, root);
        testOpenFailure(runner, root);
        testMissingFileLoadsDefaultState(runner, root);
        testPopulatedStateRoundTrip(runner, root);
        testUnicodeEscapesLoad(runner, root);
        testLoadFailuresArePreserved(runner, root);
        testJsonLeadingZeroIsRejected(runner, root);
        testInvalidStateDoesNotTruncateFile(runner, root);
    }

    removeFile(root / "empty-state.json");
    removeFile(root / "populated-state.json");
    removeFile(root / "escaped-state.json");
    removeFile(root / "truncated-state.json");
    removeFile(root / "missing-state.json");
    removeFile(root / "round-trip-state.json");
    removeFile(root / "unicode-escapes-state.json");
    removeFile(root / "empty-input.json");
    removeFile(root / "unsupported-version.json");
    removeFile(root / "invalid-state.json");
    removeFile(root / "leading-zero.json");
    removeFile(root / "preserved-on-invalid-save.json");
    std::error_code ignored;
    static_cast<void>(fs::remove(root, ignored));

    return runner.finish();
}
