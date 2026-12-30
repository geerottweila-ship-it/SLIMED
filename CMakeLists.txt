cmake_minimum_required(VERSION 3.22)
project(SLIMED VERSION 0.2.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4)
FetchContent_MakeAvailable(JUCE)

set(FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND FORMATS AU)
endif()

juce_add_plugin(SLIMED
  PRODUCT_NAME "SLIMED"
  COMPANY_NAME "Glop Audio"
  PLUGIN_MANUFACTURER_CODE Glop
  PLUGIN_CODE Slmd
  FORMATS ${FORMATS}
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  VST3_CATEGORIES Instrument Sampler)

target_sources(SLIMED PRIVATE Source/SlimedProcessor.cpp Source/SlimedEditor.cpp)
target_compile_definitions(SLIMED PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1)
target_link_libraries(SLIMED PRIVATE juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
