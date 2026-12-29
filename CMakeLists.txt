cmake_minimum_required(VERSION 3.22)
project(Gooder VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64")
include(FetchContent)
FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4)
FetchContent_MakeAvailable(juce)
juce_add_plugin(Gooder
  PRODUCT_NAME "Gooder" COMPANY_NAME "Homemade"
  PLUGIN_MANUFACTURER_CODE Hmde PLUGIN_CODE Gdr1
  FORMATS VST3)
target_sources(Gooder PRIVATE Plugin.cpp)
target_compile_definitions(Gooder PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Gooder PRIVATE juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags)
