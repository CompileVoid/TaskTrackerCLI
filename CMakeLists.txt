cmake_minimum_required(VERSION 3.31)

project(
        TaskTrackerCLI
        VERSION 0.1.0
        LANGUAGES CXX
)

add_library(
        task_tracker_core
        STATIC
        src/task_manager.cpp
        src/task.cpp
        src/json_task_storage.cpp
        src/console_app.cpp
)

target_compile_features(
        task_tracker_core
        PUBLIC cxx_std_23
)

target_include_directories(
        task_tracker_core
        PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

set_target_properties(
        task_tracker_core
        PROPERTIES CXX_EXTENSIONS OFF
)

add_executable(
        TaskTrackerCLI
        main.cpp
)

target_link_libraries(
        TaskTrackerCLI
        PRIVATE task_tracker_core
)

set_target_properties(
        TaskTrackerCLI
        PROPERTIES CXX_EXTENSIONS OFF
)

include(CTest)

if(BUILD_TESTING)
    add_executable(
            task_tracker_tests
            test/task_manager_tests.cpp
    )

    target_link_libraries(
            task_tracker_tests
            PRIVATE task_tracker_core
    )

    set_target_properties(
            task_tracker_tests
            PROPERTIES CXX_EXTENSIONS OFF
    )

    add_test(
            NAME task_tracker.unit
            COMMAND task_tracker_tests
    )

    add_executable(
            json_task_storage_tests
            test/json_task_storage_tests.cpp
    )

    target_link_libraries(
            json_task_storage_tests
            PRIVATE task_tracker_core
    )

    set_target_properties(
            json_task_storage_tests
            PROPERTIES CXX_EXTENSIONS OFF
    )

    add_test(
            NAME task_tracker.storage
            COMMAND json_task_storage_tests
    )

    add_executable(
            console_app_tests
            test/console_app_tests.cpp
    )

    target_link_libraries(
            console_app_tests
            PRIVATE task_tracker_core
    )

    set_target_properties(
            console_app_tests
            PROPERTIES CXX_EXTENSIONS OFF
    )

    add_test(
            NAME task_tracker.console
            COMMAND console_app_tests
    )
endif()
