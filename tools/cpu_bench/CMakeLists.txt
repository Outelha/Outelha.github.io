# CPU benchmark: time spent per second of audio for several configurations and sample rates.
# Results depend on the machine; they are measurements, not guarantees.
#   shobeats_cpu_bench [seconds]
add_executable(shobeats_cpu_bench Main.cpp)
target_link_libraries(shobeats_cpu_bench PRIVATE ${PRODUCT_NAME})
target_include_directories(shobeats_cpu_bench PRIVATE $<TARGET_PROPERTY:${PRODUCT_NAME},INCLUDE_DIRECTORIES>)
target_compile_definitions(shobeats_cpu_bench PRIVATE $<TARGET_PROPERTY:${PRODUCT_NAME},COMPILE_DEFINITIONS>)
