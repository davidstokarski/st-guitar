# Whole-plugin tests.  StGuitarPluginTests [--list] [--only a,b] [--snapshot <dir> [--shot text]]  (see Harness.h)
# Links the plugin's shared-code library, so it exercises the real processor. Every tests/*.cpp is compiled in.
juce_add_console_app(StGuitarPluginTests PRODUCT_NAME "StGuitarPluginTests")
file(GLOB STGUITAR_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.cpp" "${CMAKE_CURRENT_LIST_DIR}/*.h")
target_sources(StGuitarPluginTests PRIVATE ${STGUITAR_TEST_SOURCES})
target_compile_features(StGuitarPluginTests PRIVATE cxx_std_20)
target_link_libraries(StGuitarPluginTests PRIVATE STGuitar)
target_include_directories(StGuitarPluginTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../Source")
target_include_directories(StGuitarPluginTests PRIVATE $<TARGET_PROPERTY:STGuitar,INCLUDE_DIRECTORIES>)
# the plug-in's definitions, except the one the console app sets itself
target_compile_definitions(StGuitarPluginTests PRIVATE
    $<FILTER:$<TARGET_PROPERTY:STGuitar,COMPILE_DEFINITIONS>,EXCLUDE,^JUCE_STANDALONE_APPLICATION>
    $<FILTER:$<TARGET_PROPERTY:STGuitar,INTERFACE_COMPILE_DEFINITIONS>,EXCLUDE,^JUCE_STANDALONE_APPLICATION>)
if(MSVC)
    target_link_options(StGuitarPluginTests PRIVATE /STACK:8388608)     # whole processors live on the tests' stack
endif()
if(APPLE)
    target_link_libraries(StGuitarPluginTests PRIVATE "-framework AudioToolbox")
endif()
