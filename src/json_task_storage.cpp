#include "json_task_storage.h"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>


namespace
{
    [[nodiscard]]
    std::string escapeJsonString(std::string_view value)
    {
        std::string result;
        result.reserve(value.size());

        for (const char ch : value)
        {
            switch (ch)
            {
            case '"':
                result += "\\\"";
                break;
            case '\\':
                result += "\\\\";
                break;
            case '\n':
                result += "\\n";
                break;
            case '\r':
                result += "\\r";
                break;
            case '\t':
                result += "\\t";
                break;
            case '\b':
                result += "\\b";
                break;
            case '\f':
                result += "\\f";
                break;
            default:
                const auto byte = static_cast<unsigned char>(ch);

                if (byte < 0x20)
                {
                    constexpr char hex[] = "0123456789ABCDEF";

                    result += "\\u00";
                    result.push_back(hex[byte >> 4]);
                    result.push_back(hex[byte & 0x0F]);
                }
                else
                {
                    result.push_back(ch);
                }

                break;
            }
        }

        return result;
    }

    [[nodiscard]]
    std::int64_t toUnixMilliseconds(std::chrono::system_clock::time_point value) noexcept
    {
        const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(value.time_since_epoch());

        return static_cast<std::int64_t>(milliseconds.count());
    }

    [[nodiscard]]
    std::optional<std::uint8_t> hexDigitValue(char ch) noexcept
    {
        if (ch >= '0' && ch <= '9')
        {
            return static_cast<std::uint8_t>(ch - '0');
        }

        if (ch >= 'A' && ch <= 'F')
        {
            return static_cast<std::uint8_t>(ch - 'A' + 10);
        }

        if (ch >= 'a' && ch <= 'f')
        {
            return static_cast<std::uint8_t>(ch - 'a' + 10);
        }

        return std::nullopt;
    }

    [[nodiscard]]
    bool appendUtf8(std::string& output, std::uint32_t codePoint)
    {
        if (codePoint > 0x10FFFF || (codePoint >= 0xD800 && codePoint <= 0xDFFF))
        {
            return false;
        }

        if (codePoint <= 0x7F)
        {
            output.push_back(static_cast<char>(codePoint));

            return true;
        }

        if (codePoint <= 0x7FF)
        {
            const auto firstByte = 0xC0u | (codePoint >> 6);

            const auto secondByte = 0x80u | (codePoint & 0x3Fu);

            output.push_back(static_cast<char>(firstByte));

            output.push_back(static_cast<char>(secondByte));

            return true;
        }

        if (codePoint <= 0xFFFF)
        {
            const auto firstByte = 0xE0 | (codePoint >> 12);

            const auto secondByte = 0x80 | ((codePoint >> 6) & 0x3F);

            const auto thirdByte = 0x80 | (codePoint & 0x3F);

            output.push_back(static_cast<char>(firstByte));
            output.push_back(static_cast<char>(secondByte));
            output.push_back(static_cast<char>(thirdByte));

            return true;
        }

        const auto firstByte = 0xF0 | (codePoint >> 18);

        const auto secondByte = 0x80 | ((codePoint >> 12) & 0x3F);

        const auto thirdByte = 0x80 | ((codePoint >> 6) & 0x3F);

        const auto fourthByte = 0x80 | (codePoint & 0x3F);

        output.push_back(static_cast<char>(firstByte));
        output.push_back(static_cast<char>(secondByte));
        output.push_back(static_cast<char>(thirdByte));
        output.push_back(static_cast<char>(fourthByte));

        return true;
    }

    class JsonCursor
    {
    public:
        explicit JsonCursor(std::string_view text) noexcept : text_(text) {}

        [[nodiscard]]
        bool atEnd() const noexcept
        {
            return position_ >= text_.size();
        }

        [[nodiscard]]
        std::size_t position() const noexcept
        {
            return position_;
        }

        void skipWhitespace() noexcept
        {
            constexpr std::string_view whitespace{" \t\n\r"};

            while (position_ < text_.size() && whitespace.find(text_[position_]) != std::string_view::npos)
            {
                position_++;
            }
        }

        [[nodiscard]]
        bool consume(char expected) noexcept
        {
            skipWhitespace();

            if (atEnd() || text_[position_] != expected)
            {
                return false;
            }

            ++position_;
            return true;
        }

        [[nodiscard]]
        std::optional<std::string> parseString()
        {
            if (!consume('"'))
            {
                return std::nullopt;
            }

            std::string result;

            while (!atEnd())
            {
                const char current = text_[position_++];

                if (current == '"')
                {
                    return result;
                }

                if (current == '\\')
                {
                    if (atEnd())
                    {
                        return std::nullopt;
                    }

                    const char escaped = text_[position_++];

                    switch (escaped)
                    {
                    case '"':
                        result.push_back('"');
                        break;
                    case '\\':
                        result.push_back('\\');
                        break;
                    case '/':
                        result.push_back('/');
                        break;
                    case 'b':
                        result.push_back('\b');
                        break;
                    case 'f':
                        result.push_back('\f');
                        break;
                    case 'n':
                        result.push_back('\n');
                        break;
                    case 'r':
                        result.push_back('\r');
                        break;
                    case 't':
                        result.push_back('\t');
                        break;
                    case 'u':
                        {
                            const auto codeUnit = parseHexCodeUnit();

                            if (!codeUnit.has_value())
                            {
                                return std::nullopt;
                            }

                            std::uint32_t codePoint = *codeUnit;

                            if (*codeUnit >= 0xD800u && *codeUnit <= 0xDBFFu)
                            {
                                if (atEnd() || text_[position_] != '\\')
                                {
                                    return std::nullopt;
                                }
                                ++position_;

                                if (atEnd() || text_[position_] != 'u')
                                {
                                    return std::nullopt;
                                }
                                ++position_;

                                const auto lowCodeUnit = parseHexCodeUnit();

                                if (!lowCodeUnit.has_value() || *lowCodeUnit < 0xDC00u || *lowCodeUnit > 0xDFFFu)
                                {
                                    return std::nullopt;
                                }

                                const std::uint32_t highPart = static_cast<std::uint32_t>(*codeUnit) - 0xD800u;
                                const std::uint32_t lowPart = static_cast<std::uint32_t>(*lowCodeUnit) - 0xDC00u;

                                codePoint = 0x10000u + (highPart << 10) + lowPart;
                            }
                            else if (*codeUnit >= 0xDC00u && *codeUnit <= 0xDFFFu)
                            {
                                return std::nullopt;
                            }

                            if (!appendUtf8(result, codePoint))
                            {
                                return std::nullopt;
                            }

                            break;
                        }
                    default:
                        return std::nullopt;
                    }

                    continue;
                }

                if (static_cast<unsigned char>(current) < 0x20)
                {
                    return std::nullopt;
                }

                result.push_back(current);
            }

            return std::nullopt;
        }

        [[nodiscard]]
        bool consumeKey(std::string_view expected)
        {
            auto key = parseString();

            if (!key.has_value() || *key != expected)
            {
                return false;
            }

            return consume(':');
        }

        [[nodiscard]]
        std::optional<std::uint64_t> parseUnsignedInteger() noexcept
        {
            return parseInteger<std::uint64_t>();
        }

        [[nodiscard]]
        std::optional<std::int64_t> parseSignedInteger() noexcept
        {
            return parseInteger<std::int64_t>();
        }

    private:
        std::string_view text_;
        std::size_t position_{};

        [[nodiscard]]
        std::optional<std::uint16_t> parseHexCodeUnit() noexcept
        {
            std::uint16_t value = 0;

            for (std::size_t i = 0; i < 4; ++i)
            {
                if (atEnd())
                {
                    return std::nullopt;
                }

                const auto digit = hexDigitValue(text_[position_]);

                if (!digit.has_value())
                {
                    return std::nullopt;
                }

                value = static_cast<std::uint16_t>(value * 16 + *digit);

                ++position_;
            }
            return value;
        }

        template <typename Integer>
        [[nodiscard]]
        std::optional<Integer> parseInteger() noexcept
        {
            skipWhitespace();

            if (atEnd())
            {
                return std::nullopt;
            }

            Integer value{};

            const char* first = text_.data() + position_;

            const char* last = text_.data() + text_.size();

            const char* digitFirst = first;

            if (*digitFirst == '-')
            {
                ++digitFirst;
            }

            if (digitFirst != last && *digitFirst == '0' && digitFirst + 1 != last && digitFirst[1] >= '0' &&
                digitFirst[1] <= '9')
            {
                return std::nullopt;
            }

            const auto [ptr, errorCode] = std::from_chars(first, last, value);

            if (errorCode != std::errc{} || ptr == first)
            {
                return std::nullopt;
            }

            position_ += static_cast<std::size_t>(ptr - first);

            return value;
        }
    };

    [[nodiscard]]
    std::chrono::system_clock::time_point fromUnixMilliseconds(std::int64_t value) noexcept
    {
        const std::chrono::milliseconds sinceEpoch{value};

        const auto clockDuration = std::chrono::duration_cast<std::chrono::system_clock::duration>(sinceEpoch);

        return std::chrono::system_clock::time_point{clockDuration};
    }

    [[nodiscard]]
    std::optional<tasktrackercli::Task> parseTask(JsonCursor& cursor)
    {
        if (!cursor.consume('{'))
        {
            return std::nullopt;
        }

        if (!cursor.consumeKey("id"))
        {
            return std::nullopt;
        }

        const auto id = cursor.parseUnsignedInteger();

        if (!id.has_value() || !cursor.consume(','))
        {
            return std::nullopt;
        }

        if (!cursor.consumeKey("title"))
        {
            return std::nullopt;
        }

        auto title = cursor.parseString();

        if (!title.has_value() || !cursor.consume(','))
        {
            return std::nullopt;
        }

        if (!cursor.consumeKey("description"))
        {
            return std::nullopt;
        }

        auto description = cursor.parseString();

        if (!description.has_value() || !cursor.consume(','))
        {
            return std::nullopt;
        }

        if (!cursor.consumeKey("status"))
        {
            return std::nullopt;
        }

        auto statusText = cursor.parseString();

        if (!statusText.has_value() || !cursor.consume(','))
        {
            return std::nullopt;
        }

        const auto status = tasktrackercli::taskStatusFromString(*statusText);

        if (!status.has_value())
        {
            return std::nullopt;
        }

        if (!cursor.consumeKey("createdAtUnixMs"))
        {
            return std::nullopt;
        }

        auto createdAtUnixMs = cursor.parseSignedInteger();

        if (!createdAtUnixMs.has_value() || !cursor.consume(','))
        {
            return std::nullopt;
        }

        if (!cursor.consumeKey("updatedAtUnixMs"))
        {
            return std::nullopt;
        }

        auto updatedAtUnixMs = cursor.parseSignedInteger();

        if (!updatedAtUnixMs.has_value() || !cursor.consume('}'))
        {
            return std::nullopt;
        }

        return tasktrackercli::Task{*id,
                                    std::move(*title),
                                    std::move(*description),
                                    *status,
                                    fromUnixMilliseconds(*createdAtUnixMs),
                                    fromUnixMilliseconds(*updatedAtUnixMs)};
    }

    [[nodiscard]]
    std::optional<std::vector<tasktrackercli::Task>> parseTaskArray(JsonCursor& cursor)
    {
        if (!cursor.consume('['))
        {
            return std::nullopt;
        }

        std::vector<tasktrackercli::Task> tasks;

        if (cursor.consume(']'))
        {
            return tasks;
        }

        while (true)
        {
            auto task = parseTask(cursor);

            if (!task.has_value())
            {
                return std::nullopt;
            }

            tasks.push_back(std::move(*task));

            if (cursor.consume(']'))
            {
                return tasks;
            }

            if (!cursor.consume(','))
            {
                return std::nullopt;
            }
        }
    }

    [[nodiscard]]
    tasktrackercli::LoadStateResult parseState(std::string_view text)
    {
        JsonCursor cursor{text};

        if (!cursor.consume('{'))
        {
            return std::unexpected{
                tasktrackercli::StorageFailure{tasktrackercli::StorageError::malformedJson, "expected '{' at root"}};
        }

        if (!cursor.consumeKey("version"))
        {
            return std::unexpected{tasktrackercli::StorageFailure{tasktrackercli::StorageError::malformedJson,
                                                                  "expected 'version' field"}};
        }

        auto version = cursor.parseUnsignedInteger();

        if (!version.has_value())
        {
            return std::unexpected{tasktrackercli::StorageFailure{tasktrackercli::StorageError::malformedJson,
                                                                  "version must be an unsigned integer"}};
        }

        if (*version != 1)
        {
            return std::unexpected{tasktrackercli::StorageFailure{tasktrackercli::StorageError::unsupportedVersion,
                                                                  "unsupported storage version"}};
        }

        if (!cursor.consume(','))
        {
            return std::unexpected{tasktrackercli::StorageFailure{tasktrackercli::StorageError::malformedJson,
                                                                  "expected comma after version"}};
        }

        if (!cursor.consumeKey("nextId"))
        {
            return std::unexpected{
                tasktrackercli::StorageFailure{tasktrackercli::StorageError::malformedJson, "expected 'nextId' field"}};
        }

        auto nextId = cursor.parseUnsignedInteger();

        if (!nextId.has_value())
        {
            return std::unexpected{tasktrackercli::StorageFailure{tasktrackercli::StorageError::malformedJson,
                                                                  "nextId must be an unsigned integer"}};
        }

        if (!cursor.consume(','))
        {
            return std::unexpected{tasktrackercli::StorageFailure{tasktrackercli::StorageError::malformedJson,
                                                                  "expected comma after nextId"}};
        }

        if (!cursor.consumeKey("tasks"))
        {
            return std::unexpected{
                tasktrackercli::StorageFailure{tasktrackercli::StorageError::malformedJson, "expected 'tasks' field"}};
        }

        auto tasks = parseTaskArray(cursor);

        if (!tasks.has_value())
        {
            return std::unexpected{
                tasktrackercli::StorageFailure{tasktrackercli::StorageError::malformedJson, "invalid tasks array"}};
        }

        if (!cursor.consume('}'))
        {
            return std::unexpected{tasktrackercli::StorageFailure{tasktrackercli::StorageError::malformedJson,
                                                                  "expected '}' after tasks array"}};
        }

        cursor.skipWhitespace();

        if (!cursor.atEnd())
        {
            return std::unexpected{tasktrackercli::StorageFailure{tasktrackercli::StorageError::malformedJson,
                                                                  "unexpected characters after root object"}};
        }

        return tasktrackercli::TaskManagerState{std::move(*tasks), *nextId};
    }

    [[nodiscard]]
    std::expected<void, tasktrackercli::StorageFailure> validateState(const tasktrackercli::TaskManagerState& state)
    {
        std::unordered_set<tasktrackercli::TaskId> seenIds;

        seenIds.reserve(state.tasks.size());

        for (const tasktrackercli::Task& task : state.tasks)
        {
            if (task.id == 0)
            {
                return std::unexpected{tasktrackercli::StorageFailure{tasktrackercli::StorageError::invalidState,
                                                                      "task id must not be zero"}};
            }

            if (!seenIds.insert(task.id).second)
            {
                return std::unexpected{tasktrackercli::StorageFailure{tasktrackercli::StorageError::invalidState,
                                                                      "duplicate task id: " + std::to_string(task.id)}};
            }

            if (task.title.empty())
            {
                return std::unexpected{
                    tasktrackercli::StorageFailure{tasktrackercli::StorageError::invalidState,
                                                   "task title must not be empty: " + std::to_string(task.id)}};
            }

            if (task.createdAt > task.updatedAt)
            {
                return std::unexpected{
                    tasktrackercli::StorageFailure{tasktrackercli::StorageError::invalidState,
                                                   "task updatedAt precedes createdAt: " + std::to_string(task.id)}};
            }

            if (state.nextId != 0 && task.id >= state.nextId)
            {
                return std::unexpected{
                    tasktrackercli::StorageFailure{tasktrackercli::StorageError::invalidState,
                                                   "task id must be less than nextId: " + std::to_string(task.id)}};
            }
        }

        return {};
    }
} // namespace

namespace tasktrackercli
{
    JsonTaskStorage::JsonTaskStorage(std::filesystem::path filePath) : filePath_(std::move(filePath)) {}

    SaveStateResult JsonTaskStorage::save(const TaskManagerState& state) const
    {
        auto validation = validateState(state);

        if (!validation.has_value())
        {
            return validation;
        }

        std::ofstream output{filePath_, std::ios::binary | std::ios::trunc};

        if (!output)
        {
            return std::unexpected{StorageFailure{StorageError::writeFailed, "failed to open storage file"}};
        }

        output << "{\n"
               << "  \"version\": 1,\n"
               << "  \"nextId\": " << state.nextId << ",\n"
               << "  \"tasks\": [\n";

        for (std::size_t index = 0; index < state.tasks.size(); ++index)
        {
            const Task& task = state.tasks[index];

            output << "    {\n"
                   << "      \"id\": " << task.id << ",\n"
                   << "      \"title\": \"" << escapeJsonString(task.title) << "\",\n"
                   << "      \"description\": \"" << escapeJsonString(task.description) << "\",\n"
                   << "      \"status\": \"" << toString(task.status) << "\",\n"
                   << "      \"createdAtUnixMs\": " << toUnixMilliseconds(task.createdAt) << ",\n"
                   << "      \"updatedAtUnixMs\": " << toUnixMilliseconds(task.updatedAt) << "\n"
                   << "    }";

            if (index + 1 < state.tasks.size())
            {
                output << ',';
            }

            output << '\n';
        }

        output << "  ]\n"
               << "}\n";

        output.flush();

        if (!output)
        {
            return std::unexpected{StorageFailure{StorageError::writeFailed, "failed to write storage file"}};
        }

        return {};
    }

    LoadStateResult JsonTaskStorage::load() const
    {
        std::error_code filesystemError;

        const bool fileExists = std::filesystem::exists(filePath_, filesystemError);

        if (filesystemError)
        {
            return std::unexpected{StorageFailure{StorageError::readFailed,
                                                  "failed to inspect storage file: " + filesystemError.message()}};
        }

        if (!fileExists)
        {
            return TaskManagerState{};
        }

        std::ifstream input{filePath_, std::ios::binary};

        if (!input)
        {
            return std::unexpected{StorageFailure{StorageError::readFailed, "failed to open storage file for reading"}};
        }

        std::string text{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};

        if (input.bad())
        {
            return std::unexpected{StorageFailure{StorageError::readFailed, "failed while reading storage file"}};
        }

        auto parsed = parseState(text);

        if (!parsed.has_value())
        {
            return parsed;
        }

        auto validation = validateState(*parsed);

        if (!validation.has_value())
        {
            return std::unexpected{std::move(validation.error())};
        }

        return parsed;
    }

} // namespace tasktrackercli
