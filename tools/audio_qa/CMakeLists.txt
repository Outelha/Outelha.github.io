# Audio QA renders for listening tests: original generated signals through every effect.
# Writes WAV files, report.md and metrics.csv. Never part of the plugin.
#   shobeats_audio_qa <output folder>
add_executable(shobeats_audio_qa Main.cpp)
target_link_libraries(shobeats_audio_qa PRIVATE ${PRODUCT_NAME})
target_include_directories(shobeats_audio_qa PRIVATE $<TARGET_PROPERTY:${PRODUCT_NAME},INCLUDE_DIRECTORIES>)
target_compile_definitions(shobeats_audio_qa PRIVATE $<TARGET_PROPERTY:${PRODUCT_NAME},COMPILE_DEFINITIONS>)
