set_project("SanctifiedVidette")
set_version("0.7.0")

set_languages("c++20")

add_rules("mode.debug", "mode.release")

add_rules("plugin.compile_commands.autoupdate")

add_requires("glfw")

add_requires("glbinding")

local imgui_version = "v1.92.9b-docking"

local imgui_configs = {
    glfw = true,
    opengl3 = true
}

add_requires("imgui " .. imgui_version, {
    configs = imgui_configs
})

add_requires("glm")

add_requires("tinyobjloader")

add_requires("stb")

add_requires("flecs")

-- xmake has some HEINOUS issues with versions of imguizmo
-- basically, this refers to the git commit which should correspond to latest (1.10)
-- BUT xmake package maker refers to it as 1.91.3+wip.0110
-- ALSO I needed to change xmake local repo AppData\Local\.xmake\repositories\xmake-repo\packages\i\imguizmo\xmake.lua
-- instead of "local build = package:version():build()"
-- should have "local version = package:version()
-- local build = version and version:build()"
-- UPD 2: its piss broken, try just imgui & imguizmo by default
-- if broken, try fix above
-- if broken anyway, kms
add_requires("imguizmo b796ac3b861afc6e91ca74e4611effd9c9527367")

add_requireconfs("imguizmo.imgui", {
    version = imgui_version,
    configs = imgui_configs,
    override = true
})

target("SanctifiedVidette")
    set_kind("binary")
    add_files("src/*.cpp")
    add_packages("glfw", "glbinding", "imgui", "glm", "tinyobjloader", "stb", "flecs", "imguizmo")
    add_defines("GLFW_INCLUDE_NONE")
    if is_plat("linux") then
        add_syslinks("dl")
    end

    if is_plat("windows") then
        -- keep windows min/max macros from colliding with std::min/std::max
        add_defines("NOMINMAX", "WIN32_LEAN_AND_MEAN")
        add_files("assets/engine/icons/icon.rc")
    end

    -- copy shaders next to the exe after each build, so that we can load it at runtime
    after_build(function (target)
        local shaderdir = path.join(target:targetdir(), "shaders")
        os.mkdir(shaderdir)
        os.cp(path.join(os.projectdir(), "shaders", "*"), shaderdir)
        local assetsdir = path.join(target:targetdir(), "assets")
        os.mkdir(assetsdir)
        os.cp(path.join(os.projectdir(), "assets", "*"), assetsdir)
        local scenesdir = path.join(target:targetdir(), "scenes")
        os.mkdir(scenesdir)
        for _, source in ipairs(os.files(path.join(os.projectdir(), "scenes", "*.cyno"))) do
            local destination = path.join(scenesdir, path.filename(source))
            if not os.isfile(destination) then
                os.cp(source, destination)
            end
        end
    end)
target_end()

target("player-logic")
    set_kind("shared")
    set_default(true)
set_targetdir("$(builddir)/$(plat)/$(arch)/$(mode)/hotreload")
    add_files("hot_code/player_logic.cpp")
    add_includedirs("src")
    if is_plat("windows") then
        set_filename("player_logic.dll")
    elseif is_plat("macosx") then
        set_filename("player_logic.dylib")
    else
        set_filename("player_logic.so")
    end
target_end()
