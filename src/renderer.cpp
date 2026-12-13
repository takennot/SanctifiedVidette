#include "renderer.hpp"
#include "glm/ext/matrix_transform.hpp"
#include "transform.hpp"

#include <cstddef>
#include <iostream>
#include "glbinding/gl/enum.h"
#include <glbinding/gl/gl.h>
#include <glbinding/gl/functions.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <cmath>
#include <algorithm>
#include <cstdint>

namespace
{
    // floor height, for the shadows. Should probably be replaced with "proper" shadows later
    // shadows will work only on a flat floor
    constexpr float floorY = -0.8f;

    // make quad, compute normal, store 4 vertices, append 6 indices
    // used for player & goal
    void quad(MeshData& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d)
    {
        const glm::vec3 n = glm::normalize(glm::cross(b-a, c-a));
        const auto start = static_cast<std::uint32_t>(m.vertices.size());

        m.vertices.push_back({ a.x, a.y, a.z,
                               n.x, n.y, n.z,
                               0, 0 });

        m.vertices.push_back({ b.x, b.y, b.z,
                               n.x, n.y, n.z,
                               1, 0 });

        m.vertices.push_back({ c.x, c.y, c.z,
                               n.x, n.y, n.z,
                               1, 1 });

        m.vertices.push_back({ d.x, d.y, d.z,
                               n.x, n.y, n.z,
                               0, 1 });

        m.indices.insert(m.indices.end(),
                                        {
                                            start, start+1, start+2,
                                            start, start+2, start+3
                                        });
    }

    // make box, same usage as quad (player & goal)
    MeshData boxMesh()
    {
        MeshData m;
        const float s=0.5f;

        quad(m, {-s,-s, s}, { s,-s, s}, { s, s, s}, {-s, s, s});
        quad(m, { s,-s,-s}, {-s,-s,-s}, {-s, s,-s}, { s, s,-s});
        quad(m, { s,-s, s}, { s,-s,-s}, { s, s,-s}, { s, s, s});
        quad(m, {-s,-s,-s}, {-s,-s, s}, {-s, s, s}, {-s, s,-s});
        quad(m, {-s, s, s}, { s, s, s}, { s, s,-s}, {-s, s,-s});
        quad(m, {-s,-s,-s}, { s,-s,-s}, { s,-s, s}, {-s,-s, s});

        return m;
    }

    // uses UV now
    MeshData makeFloor()
    {
        MeshData md;
        constexpr float s = 25.0f;

        // uv - 00, 20
        // 20, 00 to repeat texture at x and/or z
        md.vertices =
        {
            {-s, floorY,  s, 0, 1, 0, 0, 0   },
            { s, floorY,  s, 0, 1, 0, 20, 0  },
            { s, floorY, -s, 0, 1, 0, 20, 20 },
            {-s, floorY, -s, 0, 1, 0, 0, 20  }
        };

        md.indices = {0, 1, 2, 0, 2, 3};

        return md;
    }

    // helper function - make model matrix that scales a cube & places it at world pos.
    // create clean identity matrix, apply translation aka movement, apply scale.
    glm::mat4 translateScale(glm::vec3 pos, glm::vec3 scale)
    {
        return glm::scale(glm::translate(glm::mat4(1.0f), pos), scale);
    }
}

bool Renderer::initialize(AssetCache& assets)
{
    program_ = createProgram(worldShaders_.vertexPath, worldShaders_.fragmentPath);

    if (!program_)
    {
        return false;
    }

    uniforms_ = findUniforms(program_);
    floor_ = uploadMesh(makeFloor());
    cube_ = uploadMesh(boxMesh());
    floorTexture_ = assets.loadOrGetTexture("assets/textures/trak_tile_y.jpg");

    // One pixel int framebuffer for very precise object picking.
    pickProgram_ = createProgram(pickShaders_.vertexPath, pickShaders_.fragmentPath);

    if (!pickProgram_)
    {
        return false;
    }

    pickMvp_ = gl::glGetUniformLocation(pickProgram_, "uMVP");
    pickId_ = gl::glGetUniformLocation(pickProgram_, "uObjectId");

    gl::glGenFramebuffers(1, &pickFramebuffer_);
    gl::glBindFramebuffer(gl::GL_FRAMEBUFFER, pickFramebuffer_);
    gl::glGenTextures(1, &pickColor_);
    gl::glBindTexture(gl::GL_TEXTURE_2D, pickColor_);
    gl::glTexImage2D(gl::GL_TEXTURE_2D, 0, gl::GL_R32UI, 1, 1, 0, gl::GL_RED_INTEGER, gl::GL_UNSIGNED_INT, nullptr);
    gl::glTexParameteri(gl::GL_TEXTURE_2D, gl::GL_TEXTURE_MIN_FILTER, static_cast<gl::GLint>(gl::GL_NEAREST));
    gl::glTexParameteri(gl::GL_TEXTURE_2D, gl::GL_TEXTURE_MAG_FILTER, static_cast<gl::GLint>(gl::GL_NEAREST));
    gl::glFramebufferTexture2D(gl::GL_FRAMEBUFFER, gl::GL_COLOR_ATTACHMENT0, gl::GL_TEXTURE_2D, pickColor_, 0);
    gl::glGenRenderbuffers(1, &pickDepth_);
    gl::glBindRenderbuffer(gl::GL_RENDERBUFFER, pickDepth_);
    gl::glRenderbufferStorage(gl::GL_RENDERBUFFER, gl::GL_DEPTH_COMPONENT24, 1, 1);
    gl::glFramebufferRenderbuffer(gl::GL_FRAMEBUFFER, gl::GL_DEPTH_ATTACHMENT, gl::GL_RENDERBUFFER, pickDepth_);
    gl::glDrawBuffer(gl::GL_COLOR_ATTACHMENT0);
    gl::glReadBuffer(gl::GL_COLOR_ATTACHMENT0);

    const bool ready = gl::glCheckFramebufferStatus(gl::GL_FRAMEBUFFER) == gl::GL_FRAMEBUFFER_COMPLETE;

    gl::glBindFramebuffer(gl::GL_FRAMEBUFFER, 0);
    gl::glBindRenderbuffer(gl::GL_RENDERBUFFER, 0);
    gl::glBindTexture(gl::GL_TEXTURE_2D, 0);

    if (!ready)
    {
        std::cerr << "Editor picking framebuffer is incomplete\n";
    }

    return ready && floor_.vao != 0 && cube_.vao != 0;
}

// Called before the frame draws anything
void Renderer::pollShaders()
{
    // if new compiled is ok - get new uniform locations, delete old program, use new
    // if not ok - print error, discard new, keep old
    // dirty clears on both
    auto reload = [&](ShaderDependencies& sources, gl::GLuint& program, bool picking)
    {
        sources.poll();

        if (!sources.consumeDirty())
        {
            return;
        }

        std::cerr << "Reloading shader program: " << sources.vertexPath << " + " << sources.fragmentPath << '\n';

        const gl::GLuint replacement = createProgram(sources.vertexPath, sources.fragmentPath);

        if (!replacement)
        {
            reloadStatus_ = "Shader reload failed: " + sources.fragmentPath + " (old program kept; see console)";
            return;
        }

        // Uniform locations belong to the newly linked program, not the old one.
        if (picking)
        {
            const auto mvp = gl::glGetUniformLocation(replacement, "uMVP");
            const auto id = gl::glGetUniformLocation(replacement, "uObjectId");

            if (mvp < 0 || id < 0)
            {
                gl::glDeleteProgram(replacement);
                reloadStatus_ = "Picking shader missing required uniforms; old program kept";
                std::cerr << reloadStatus_ << '\n';
                return;
            }

            pickMvp_ = mvp;
            pickId_ = id;
        }
        else
        {
            uniforms_ = findUniforms(replacement);
        }

        gl::glUseProgram(0);
        gl::glDeleteProgram(program);

        program = replacement;
        reloadStatus_ = "Reloaded " + sources.fragmentPath;
    };

    reload(worldShaders_, program_, false);
    reload(pickShaders_, pickProgram_, true);
}

// Use the same geometry for the visible scene and the integer id picking pass.
// A negative viewer index means the editor camera, which can see both players.
namespace
{
    // returns true for non players or for editor view (viewerIndex < 0).
    // when playing, player is only visible in multiplayer & only from other players camera.
    // so this lets us not render own body & hide inactive p2 in sp
    bool playerVisible(const Player* player, int viewerIndex, const RenderOptions& options)
    {
        if (!player || viewerIndex < 0)
        {
            return true;
        }

        return options.multiplayer && player->index != viewerIndex;
    }

    // used by normal drawing, shadows & picking
    // this func supplies entity id, gpu mesh, model matrix, tint, texture id, textured flag & indicator flag to the caller.
    // that caller decides whether to shade, draw shadow or output a picking id.
    template<class Draw>
    void visitVisuals(const GameWorld& ecs, const AssetCache& assets, const RenderOptions& options, const GPU_Mesh& cube, int viewerIndex, Draw&& draw)
    {
        // Mesh entities are processed through the cached Flecs render query.
        ecs.eachRenderable([&](flecs::entity entity, const Position& position, const Orientation& orientation, const Scale& scale, const Mesh& meshComponent)
        {
            const Player* player = entity.try_get<Player>();

            if (!playerVisible(player, viewerIndex, options))
            {
                return;
            }

            const ModelAsset* asset = assets.find(meshComponent.model);

            if (!asset)
            {
                return;
            }

            const GPU_Mesh* mesh = options.customLoader ? &asset->custom : &asset->external;

            if (!mesh->vao)
            {
                mesh = options.customLoader ? &asset->external : &asset->custom;
            }

            if (!mesh->vao)
            {
                return;
            }

            const Texture* texture = entity.try_get<Texture>();
            gl::GLuint textureId = asset->texture;

            if (texture && texture->path != "default")
            {
                textureId = assets.findTexture(texture->path);
            }

            const bool textured = !texture || texture->path != "none";
            // this is for -z facing meshes
            // draw(entity.id(), *mesh, entityModelMatrix(position, orientation, scale, player != nullptr), glm::vec3(1), textureId, textured, false);

            glm::mat4 model = entityModelMatrix(position, orientation, scale, player != nullptr);

            if (player != nullptr)
            {
                model = glm::rotate(model, glm::radians(180.0f), glm::vec3(0, 1, 0));
            }

            draw(entity.id(), *mesh, model, glm::vec3(1), textureId, textured, false);
        });

        // Lowkey could replace this with a flecs query
        // Required gameplay entities still have a visible fallback if their Mesh is removed.
        // The direction marker is independent of the chosen player mesh.
        // so this loop loops all scene ids and checks player/goal
        for (auto entity : ecs.entities())
        {
            const Player* player = entity.try_get<Player>();
            const bool goal = entity.has<Goal>();

            if ((!player && !goal) || !playerVisible(player, viewerIndex, options))
            {
                continue;
            }

            EntityData data;

            if (!ecs.readEntity(entity.id(), data))
            {
                continue;
            }

            const auto base = entityModelMatrix(data.position, data.orientation, data.scale, player != nullptr);
            const glm::vec3 color = player && player->index == 0 ? glm::vec3(0.26f,0.72f,1.0f) : glm::vec3(1.0f,0.52f,0.18f);

            // draw a cube with local offset, dimensions & tint
            auto part = [&](glm::vec3 offset, glm::vec3 dimensions, glm::vec3 tint)
            {
                // Texture overrides are also usable on the procedural fallback geometry.
                gl::GLuint textureId = 0;
                if (data.texture && data.texture->path != "default" && data.texture->path != "none")
                {
                    textureId = assets.findTexture(data.texture->path);
                }

                // translateSCale makes local transform
                draw(entity.id(), cube, base * translateScale(offset, dimensions), tint, textureId, textureId != 0, false);
            };

            // if player has no mesh - draw body + head
            // if goal has no mesh - draw pillar + cap
            if (!data.mesh)
            {
                if (player)
                {
                    part({0,-0.96f,0}, {0.55f,1.2f,0.40f}, color);
                    part({0,-0.18f,0}, {0.45f,0.45f,0.45f}, color*0.78f);
                }
                else
                {
                    part({0,0,0}, {0.8f,1.5f,0.8f}, {0.2f,1.0f,0.38f});
                    part({0,0.98f,0}, {1.1f,0.18f,1.1f}, {0.93f,0.89f,0.24f});
                }
            }
        }
    }
}

void Renderer::drawWorld(const GameWorld& ecs, const AssetCache& assets,
                         const RenderOptions& options, bool shadow, int viewerIndex, flecs::entity_t selected)
{
    // man WHAT AM I COOKING
    visitVisuals(ecs, assets, options, cube_, viewerIndex,
                 [&](flecs::entity_t id, const GPU_Mesh& mesh, const glm::mat4& matrix,
                 glm::vec3 tint, gl::GLuint texture, bool textured, bool indicator)
    {
        // Direction markers are selectable geometry, but they do not cast shadows.
        if (shadow)
        {
            return;
        }

        // if selected make it warmer
        if (id == selected && !shadow)
        {
            tint *= glm::vec3(1.0f, 0.78f, 0.38f);
        }

        drawMesh(mesh, uniforms_, matrix, tint, texture, shadow, options.textures && textured, options.showNormals);
    });
}

// args:
// other - player we want to see / draw.
// playerIndex - which player the avatar represents
// shadow - shadow
// options - render options
// TODO: rewrite later to use a normal mesh instead of this goofy trash
void Renderer::drawAvatar(const CameraPose& other, int playerIndex, bool shadow, const RenderOptions& options)
{
    // P1 - blue, P2 - orange
    const glm::vec3 color = playerIndex == 0 ? glm::vec3(0.26f, 0.72f, 1.0f)
                                             : glm::vec3(1.0f, 0.52f, 0.18f);

    // get eye pos / camera pos
    glm::vec3 pos = asVec3(other.position);

    // make body
    // move one cube down by 0.96 units
    // stretch the cube to make a torso ish looking thingy
    // texture id is 0 because it is untextured for now
    drawMesh(cube_, uniforms_, translateScale(pos + glm::vec3(0, -0.96f, 0), {0.55f, 1.2f, 0.40f}),
             color, 0, shadow, false, options.showNormals);

    // make head
    // smaller cube slightly below eye level
    // multiply color by 0.78 to make it a lil darker
    drawMesh(cube_, uniforms_, translateScale(pos + glm::vec3(0, -0.18f, 0), {0.45f, 0.45f, 0.45f}),
             color * 0.78f, 0, shadow, false, options.showNormals);

    // A "nose" ish thingy, to show which direction player is facing
    // only this rotates with yaw
    // replace later with a head that rotates instead maybe?
    drawMesh(cube_, uniforms_, translateScale(pos + glm::vec3(0, -0.19f, 0) + forward(other.orientation) * 0.29f, {0.12f, 0.13f, 0.12f}),
             glm::vec3(0.1f), 0, shadow, false, options.showNormals);
}

void Renderer::drawGoal(const Position& goal, bool shadow, const RenderOptions& options)
{
    // goal doesn't need shadow (for now at least, maybe can have it in the future)
    if (shadow)
    {
        return;
    }

    // get the goal pos from scene data
    const glm::vec3 p(goal.x, goal.y, goal.z);

    // draw one green ish kinda thing & one yellow ish kinda thing
    // textures disabled so we can see the tint colors
    // TODO: rewrite to use a normal mesh later, maybe use shadows
    drawMesh(cube_, uniforms_, translateScale(p, {0.8f, 1.5f, 0.8f}),
            {0.2f, 1.0f, 0.38f}, 0, false, false, options.showNormals);

    drawMesh(cube_, uniforms_, translateScale(p + glm::vec3(0, 0.98f, 0), {1.1f, 0.18f, 1.1f}),
            {0.93f, 0.89f, 0.24f}, 0, false, false, options.showNormals);
}

// fml.
// args: go to .hpp
void Renderer::drawViewport(int x, int y, int width, int height, int viewerIndex,
                            const GameWorld& ecs,
                            const AssetCache& assets, const RenderOptions& options, const CameraPose* editorCamera, flecs::entity_t selected)
{
    // check rectangle size & ignore if impossible
    if (width <= 0 || height <= 0)
    {
        return;
    }

    // Scissor restricts rendering & glClear to this player's viewport, including depth/stencil.
    // glViewport tells opengl which "subwindow" to use. Also it controls mapping of coordinates.
    gl::glEnable(gl::GL_SCISSOR_TEST);
    gl::glScissor(x, y, width, height);
    gl::glViewport(x, y, width, height);
    gl::glClearColor(0.09f, 0.12f, 0.20f, 1.0f);
    gl::glClearStencil(0);
    gl::glClear(gl::GL_COLOR_BUFFER_BIT | gl::GL_DEPTH_BUFFER_BIT | gl::GL_STENCIL_BUFFER_BIT);

    // depth testing, msaa, culling, wireframe, selecting shader
    gl::glEnable(gl::GL_DEPTH_TEST);
    gl::glEnable(gl::GL_MULTISAMPLE);

    if (options.cullFaces)
    {
        gl::glEnable(gl::GL_CULL_FACE);

        // if you hate your eyes
        // gl::glCullFace(options.faceCullMode == 0 ? gl::GL_FRONT : options.faceCullMode == 2 ? gl::GL_FRONT_AND_BACK : gl::GL_BACK);

        // if you like your eyes
        switch (options.faceCullMode)
        {
            case 0:
                gl::glCullFace(gl::GL_FRONT);
                break;
            case 2:
                // why do I even have this?
                gl::glCullFace(gl::GL_FRONT_AND_BACK);
                break;
            default:
                gl::glCullFace(gl::GL_BACK);
                break;
        }
    }
    else
    {
        gl::glDisable(gl::GL_CULL_FACE);
    }

    // TERNARY IN TERNARY IN ONE LINERS WE BELIEVE
    gl::glPolygonMode(gl::GL_FRONT_AND_BACK,
                      options.polygonMode == 1 ? gl::GL_LINE :
                      options.polygonMode == 2 ? gl::GL_POINT :
                                                 gl::GL_FILL);

    gl::glUseProgram(program_);

    // choose this viewer's camera
    // choose separate editor pose if supplied, otherwise the gameplay camera
    const glm::mat4 view = viewMatrix(editorCamera ? *editorCamera : ecs.camera(viewerIndex));
    const glm::mat4 projection = projectionMatrix(width, height, options);

    // upload uniforms
    gl::glUniformMatrix4fv(uniforms_.view, 1, gl::GL_FALSE, glm::value_ptr(view));
    gl::glUniformMatrix4fv(uniforms_.projection, 1, gl::GL_FALSE, glm::value_ptr(projection));
    glm::vec3 light = glm::normalize(options.lightDirection);
    gl::glUniform3f(uniforms_.lightDirection, light.x, light.y, light.z);
    gl::glUniform1i(uniforms_.albedo, 0);

    // draw ground
    drawMesh(floor_, uniforms_, glm::mat4(1.0f), glm::vec3(1), floorTexture_, false, options.textures, options.showNormals);

    // draw shadows
    if (options.shadows && options.polygonMode == 0)
    {
        // shadows
        // enable per pixel counter
        gl::glEnable(gl::GL_STENCIL_TEST);
        // write to all 8 bits
        gl::glStencilMask(0xFF);
        // pass only if counter is 0
        gl::glStencilFunc(gl::GL_EQUAL, 0, 0xFF);
        // If stencil fails: keep. If depth fails: keep. If both pass: add 1
        gl::glStencilOp(gl::GL_KEEP, gl::GL_KEEP, gl::GL_INCR);
        // Shadows don't write depth, so they can't block anything drawn later
        gl::glDepthMask(gl::GL_FALSE);  // Keep the floor depth.
        // for transparency
        gl::glEnable(gl::GL_BLEND);
        // shadow * alpha + floor * (1 - alpha)
        // https://registry.khronos.org/OpenGL-Refpages/gl4/html/glBlendFunc.xhtml
        // "Transparency is best implemented using blend function (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)" - straight up yoinked from docs
        // Example with red color - if floor is 0.4 in red value and shadow is 0.02 in red - 0.02 * 0.52 (because we set alpha to 0.52 in the frag shader) + 0.4 * 0.48 (because 100-52) = 0.2024
        gl::glBlendFunc(gl::GL_SRC_ALPHA, gl::GL_ONE_MINUS_SRC_ALPHA);

        // -1 index for camera means editor camera so both players can be seen
        drawWorld(ecs, assets, options, true, editorCamera ? -1 : viewerIndex);

        gl::glDisable(gl::GL_BLEND);
        gl::glDisable(gl::GL_STENCIL_TEST);
        gl::glDepthMask(gl::GL_TRUE);
    }

    // Custom meshes and procedural fallback visuals use the same path.
    drawWorld(ecs, assets, options, false, editorCamera ? -1 : viewerIndex, selected);

    // unbind vao, disable wireframe so that imgui doesnt get wireframed, disable culling, disable scissor
    gl::glBindVertexArray(0);
    gl::glPolygonMode(gl::GL_FRONT_AND_BACK, gl::GL_FILL); // don't wireframe imgui
    gl::glDisable(gl::GL_CULL_FACE);
    gl::glDisable(gl::GL_SCISSOR_TEST);
}

// cleanup
void Renderer::shutdown()
{
    if (pickProgram_)
    {
        gl::glDeleteProgram(pickProgram_);
    }

    if (pickFramebuffer_)
    {
        gl::glDeleteFramebuffers(1, &pickFramebuffer_);
    }

    if (pickDepth_)
    {
        gl::glDeleteRenderbuffers(1, &pickDepth_);
    }

    if (pickColor_)
    {
        gl::glDeleteTextures(1, &pickColor_);
    }

    // The AssetCache owns the floor texture now.
    floorTexture_ = 0;
    destroyMesh(cube_);
    destroyMesh(floor_);

    if (program_)
    {
        gl::glDeleteProgram(program_);
    }

    program_ = 0;
}

// since viewport panel can resize now, width & height should come from scene render target instead of glfw window
glm::mat4 Renderer::projectionMatrix(int width, int height, const RenderOptions& options)
{
    const float aspect = static_cast<float>(width) / static_cast<float>(height);

    if (options.perspective)
    {
        return glm::perspective(glm::radians(options.fovDegrees), aspect, 0.01f, 160.0f);
    }

    return glm::ortho(-7.0f * aspect, 7.0f * aspect, -7.0f, 7.0f, 0.01f, 160.0f);
}

// basically, return the id of an entity.
flecs::entity_t Renderer::pick(int pixelX, int pixelY, int width, int height,
                              const CameraPose& camera, const GameWorld& ecs,
                              const AssetCache& assets, const RenderOptions& options)
{
    if (pixelX < 0 || pixelY < 0 || pixelX >= width || pixelY >= height)
    {
        return 0;
    }

    gl::glBindFramebuffer(gl::GL_FRAMEBUFFER, pickFramebuffer_);

    // Shift the same fullsize viewport so the clicked pixel lands on the 1x1 target.
    // Basically, imagine that scene image is 800x600 & clicked framebuffer pixel is at (400, 300).
    // Usually, glViewport(0,0,800,600) would map geometry into the entire image.
    // BUT glViewport(-400,-300,800,600) has the same scale/projection but offsets all window space coords by (-400,-300).
    // The clicked pixel now maps to (0,0) in the tiny framebuffer.
    gl::glViewport(-pixelX, -pixelY, width, height);
    gl::glDisable(gl::GL_SCISSOR_TEST);
    gl::glDisable(gl::GL_STENCIL_TEST);
    gl::glDisable(gl::GL_BLEND);
    gl::glDisable(gl::GL_CULL_FACE);
    gl::glEnable(gl::GL_DEPTH_TEST);
    gl::glDepthMask(gl::GL_TRUE);
    gl::glPolygonMode(gl::GL_FRONT_AND_BACK, gl::GL_FILL);

    const gl::GLuint empty[4] = {0, 0, 0, 0};

    gl::glClearBufferuiv(gl::GL_COLOR, 0, empty);
    gl::glClear(gl::GL_DEPTH_BUFFER_BIT);
    gl::glUseProgram(pickProgram_);

    const glm::mat4 viewProjection = projectionMatrix(width, height, options) * viewMatrix(camera);

    // submit ids
    // this is a local lambda that captures its context by ref
    auto drawId = [&](const GPU_Mesh& mesh, const glm::mat4& model, gl::GLuint id)
    {
        // for each draw, multiply viewProjection by model.
        // upload matrix & unsigned id, bind the mesh vao & do glDrawElements
        const glm::mat4 mvp = viewProjection * model;
        gl::glUniformMatrix4fv(pickMvp_, 1, gl::GL_FALSE, glm::value_ptr(mvp));
        gl::glUniform1ui(pickId_, id);
        gl::glBindVertexArray(mesh.vao);
        gl::glDrawElements(gl::GL_TRIANGLES, mesh.indexCount, gl::GL_UNSIGNED_INT, nullptr);
    };

    // floor is submitted with id 0, so it blocks geometry behind it, but cant be selected
    drawId(floor_, glm::mat4(1.0f), 0);
    std::vector<flecs::entity_t> ids{0};
    // for every submitted visual, take current vector size as temp id, append full flecs entity id & draw
    visitVisuals(ecs, assets, options, cube_, -1,
                 [&](flecs::entity_t entity, const GPU_Mesh& mesh, const glm::mat4& model,
                 glm::vec3, gl::GLuint, bool, bool)
    {
        const auto id = static_cast<gl::GLuint>(ids.size());
        ids.push_back(entity);
        drawId(mesh, model, id);
    });

    gl::GLuint hit = 0;
    // this copies int at target pixel into hit
    gl::glReadPixels(0, 0, 1, 1, gl::GL_RED_INTEGER, gl::GL_UNSIGNED_INT, &hit);
    // restore framebuffer 0, unbind vao, reset viewport
    // call before ViewportTarget::begin()
    gl::glBindVertexArray(0);
    gl::glBindFramebuffer(gl::GL_FRAMEBUFFER, 0);
    gl::glViewport(0, 0, width, height);
    gl::glUseProgram(0);

    // check index before indexing ids, 0 is no selection
    return hit < ids.size() ? ids[hit] : 0;
}
