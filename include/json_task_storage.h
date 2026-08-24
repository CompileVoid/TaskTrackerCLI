#pragma once

#include "task_manager.h"

#include <expected>
#include <filesystem>
#include <string>

namespace tasktrackercli
{
    enum class StorageError
    {
        readFailed,
        writeFailed,
        malformedJson,
        invalidState,
        unsupportedVersion
    };

    struct StorageFailure
    {
        StorageError code{};
        std::string message;
    };

    using LoadStateResult = std::expected<TaskManagerState, StorageFailure>;

    using SaveStateResult = std::expected<void, StorageFailure>;

    class JsonTaskStorage
    {
    public:
        explicit JsonTaskStorage(std::filesystem::path filePath);

        [[nodiscard]]
        LoadStateResult load() const;

        [[nodiscard]]
        SaveStateResult save(const TaskManagerState& state) const;

    private:
        std::filesystem::path filePath_;
    };
} // namespace tasktrackercli
