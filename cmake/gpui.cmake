# Match gpui-kit-cpp's non-amalgam Windows build without generating files
# in the dependency checkout. The JavaScript shell and editor linter are optional.
set(GPUI_KIT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../gpui-kit-cpp" CACHE PATH
    "Path to the gpui-kit-cpp source checkout")
get_filename_component(gpui_src "${GPUI_KIT_DIR}/src" ABSOLUTE)
if(NOT EXISTS "${gpui_src}/gpui/gpui.h")
    message(FATAL_ERROR "Cannot find gpui-kit-cpp. Set -DGPUI_KIT_DIR=... to its root.")
endif()

file(GLOB_RECURSE gpui_sources CONFIGURE_DEPENDS RELATIVE "${gpui_src}" "${gpui_src}/*.cpp")
list(FILTER gpui_sources EXCLUDE REGEX "_(linux|mac|ios|android|wasm|inotify|posix)\\.cpp$")
list(FILTER gpui_sources EXCLUDE REGEX "^(autocorrect|component_shell|shell|markdown-mini|html5ever-mini)/")
list(TRANSFORM gpui_sources PREPEND "${gpui_src}/")
add_library(gpui STATIC ${gpui_sources})
source_group(TREE "${gpui_src}" FILES ${gpui_sources})
target_include_directories(gpui SYSTEM PUBLIC "${gpui_src}" "${gpui_src}/gpui")
# DEBUG changes base::Vec's layout, including fields embedded in InputState.
target_compile_definitions(gpui PRIVATE _HAS_EXCEPTIONS=0 PUBLIC $<$<CONFIG:Debug>:DEBUG>)
target_compile_options(gpui PRIVATE /EHs-c- /GR- /bigobj /MP /wd4996)
target_precompile_headers(gpui PRIVATE
    <markdown/markdown.h> <base/lib.h> <ui/lib.h> <gpui/paint.h>
    <gpui/assets.h> <gpui/svg.h> <gpui/accessibility_win.h>
    <sys/executor.h> <fps/fps.h>)
target_link_libraries(gpui PUBLIC
    d2d1 d3d11 dxgi dcomp dwrite dwmapi psapi ole32 uiautomationcore
    windowscodecs user32 imm32 gdi32 gdiplus shlwapi uxtheme comctl32
    oleaut32 shell32 winhttp advapi32 pdh)
