# Backward-compatibility renderer: renders every built-in preset through the processor and
# writes raw float output (and the saved plugin state) so two builds can be compared.
#   shobeats_compat_render <output folder>
add_executable(shobeats_compat_render Main.cpp)
target_link_libraries(shobeats_compat_render PRIVATE ${PRODUCT_NAME})
target_include_directories(shobeats_compat_render PRIVATE $<TARGET_PROPERTY:${PRODUCT_NAME},INCLUDE_DIRECTORIES>)
target_compile_definitions(shobeats_compat_render PRIVATE $<TARGET_PROPERTY:${PRODUCT_NAME},COMPILE_DEFINITIONS>)
