-- Flash: Reborn native build (Xmake).
-- Configure Qt once with:  xmake f --qt=/path/to/Qt/6.8.3/gcc_64 -m release -y

set_project("flashreborn")
set_version("0.1.0")
set_xmakever("2.9.0")
set_languages("c++23")
set_encodings("utf-8")

add_rules("mode.debug", "mode.release")
if is_mode("debug") then
    set_symbols("debug")
    set_optimize("none")
    if is_plat("windows") then
        set_runtimes("MDd")
    end
else
    set_symbols("hidden")
    set_strip("all")
    set_optimize("fast")
    if is_plat("windows") then
        -- Qt's MSVC libraries use the dynamic CRT; a static (/MT) runtime causes
        -- LNK2038 RuntimeLibrary mismatches when linking.
        set_runtimes("MD")
    end
end

local function fbr_warnings()
    add_cxflags("-Wall", "-Wextra", "-Wno-unused-parameter", {tools = {"gcc", "clang"}})
    add_cxflags("/W3", {tools = {"msvc"}})
end

-- ---- Native libraries -------------------------------------------------------

target("fbr_core")
    set_kind("static")
    add_includedirs("include", {public = true})
    add_files("src/core/*.cpp")
    fbr_warnings()

target("fbr_document")
    set_kind("static")
    add_deps("fbr_core")
    add_files("src/document/*.cpp")
    fbr_warnings()

target("fbr_animation")
    set_kind("static")
    add_deps("fbr_document")
    add_files("src/animation/*.cpp")
    fbr_warnings()

target("fbr_renderer")
    set_kind("static")
    add_deps("fbr_document", "fbr_animation")
    add_files("src/renderer/SceneRenderer.cpp")
    fbr_warnings()

target("fbr_scripting")
    set_kind("static")
    add_deps("fbr_document")
    add_files("src/scripting/*.cpp")
    fbr_warnings()

target("fbr_runtime")
    set_kind("static")
    add_deps("fbr_scripting", "fbr_document", "fbr_core")
    add_files("src/runtime/*.cpp")
    fbr_warnings()

target("fbr_export")
    set_kind("static")
    add_deps("fbr_core", "fbr_document", "fbr_animation", "fbr_scripting")
    add_files("src/export/*.cpp")
    fbr_warnings()

target("fbr_cli")
    set_kind("binary")
    add_deps("fbr_export", "fbr_scripting", "fbr_document", "fbr_core")
    add_files("src/cli/main.cpp")
    fbr_warnings()

target("fbr_qt")
    set_kind("static")
    add_rules("qt.static")
    add_frameworks("QtGui")
    add_deps("fbr_document", "fbr_animation", "fbr_renderer")
    add_files("src/renderer/QtCanvas.cpp")
    add_files("src/renderer/QtCanvas.h")
    fbr_warnings()

-- ---- Studio application -----------------------------------------------------

target("fbr_plugins")
    set_kind("static")
    add_deps("fbr_core", "fbr_document")
    add_files("src/plugins/PluginManager.cpp")
    if is_plat("linux", "bsd") then
        add_syslinks("dl")
    end
    fbr_warnings()

target("fbr_example_plugin")
    set_kind("shared")
    set_targetdir("plugins/example_plugin")
    add_includedirs("include", {public = true})
    add_files("plugins/example_plugin/example_plugin.cpp")
    fbr_warnings()

target("fbr_studio")
    set_kind("binary")
    add_rules("qt.widgetapp")
    add_frameworks("QtWidgets", "QtGui", "QtCore")
    add_deps("fbr_qt", "fbr_export", "fbr_runtime", "fbr_scripting", "fbr_animation", "fbr_document", "fbr_core", "fbr_plugins")
    add_includedirs("src/studio")
    add_files("src/studio/*.cpp")
    add_files("src/studio/*.h")
    fbr_warnings()

-- ---- Tests ------------------------------------------------------------------

if has_config("fbr_tests") or os.isdir("tests/unit") then
    target("test_core")
        set_kind("binary")
        set_default(false)
        add_deps("fbr_core", "fbr_document", "fbr_animation")
        add_includedirs("tests/framework")
        add_files("tests/unit/test_core.cpp")
        fbr_warnings()

    target("test_scripting")
        set_kind("binary")
        set_default(false)
        add_deps("fbr_scripting", "fbr_runtime")
        add_includedirs("tests/framework")
        add_files("tests/unit/test_scripting.cpp")
        fbr_warnings()

    target("test_plugins")
        set_kind("binary")
        set_default(false)
        add_deps("fbr_plugins")
        add_includedirs("tests/framework")
        add_files("tests/unit/test_plugins.cpp")
        fbr_warnings()

    target("test_export")
        set_kind("binary")
        set_default(false)
        add_deps("fbr_export", "fbr_scripting")
        add_includedirs("tests/framework")
        add_files("tests/unit/test_export.cpp")
        fbr_warnings()
end
