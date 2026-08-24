#include "console_app.h"
#include "json_task_storage.h"
#include "task_manager.h"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <utility>

int main()
{
    using namespace tasktrackercli;

    const JsonTaskStorage storage{
        std::filesystem::path{"tasks.json"}};

    auto loaded = storage.load();

    if (!loaded.has_value())
    {
        std::cerr << "Failed to load tasks: "
                  << loaded.error().message
                  << '\n';
        return EXIT_FAILURE;
    }

    TaskManager manager{std::move(*loaded)};

    ConsoleApp app{manager, std::cin, std::cout};
    app.run();

    const auto saved = storage.save(
        manager.snapshot());

    if (!saved.has_value())
    {
        std::cerr << "Failed to save tasks: "
                  << saved.error().message
                  << '\n';
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
