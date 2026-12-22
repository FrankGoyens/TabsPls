project(EscapePod)

add_executable(EscapePod main.cpp)
install(TARGETS EscapePod)

target_link_libraries(EscapePod PRIVATE Qt6::Widgets)
