include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/CPM.cmake)

if (NOT TARGET Catch2::Catch2WithMain)
    CPMAddPackage("gh:catchorg/Catch2@3.7.1")
endif ()

add_executable(sst-jucegui-tests wheel_math_tests.cpp)
target_include_directories(sst-jucegui-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../include)
target_link_libraries(sst-jucegui-tests PRIVATE Catch2::Catch2WithMain)
add_test(NAME sst-jucegui-tests COMMAND sst-jucegui-tests)
