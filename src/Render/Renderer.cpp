#include "Renderer.h"
#include "../Application/Application.h"
#include "../Resource/ShaderManager.h"
#include "../Resource/TextureManager.h"
#include "../Player/Player.h"
#include "../World/World.h"

Renderer &Renderer::GetInstance()
{
    static Renderer __instance;
    return __instance;
}

#include <cmath>
#include <cstddef>
void Renderer::init()
{
    /*          square mesh         */
    float square_vertices[] = {
        0.5f, 0.5f, 0.0f,   1.0f, 1.0f, // right top
        0.5f, -0.5f, 0.0f,  1.0f, 0.0f, // right bottom
        -0.5f, -0.5f, 0.0f, 0.0f, 0.0f, // left bottom
        -0.5f, 0.5f, 0.0f,  0.0f, 1.0f  // left top
    };

    unsigned int square_indices[] = {
        0, 1, 3, // first triangle
        1, 2, 3  // second triangle
    };

    //create
    squareMesh.vao.create();
    squareMesh.vbo.create();
    squareMesh.ebo.create();

    //vertex vbo
    squareMesh.vbo.setData(sizeof(square_vertices), square_vertices);
    squareMesh.vao.bind();
    squareMesh.ebo.setData(sizeof(square_indices), square_indices);
    squareMesh.vao.addVBO(0, squareMesh.vbo, 3, 5 * sizeof(float), 0);
    squareMesh.vao.addVBO(1, squareMesh.vbo, 2, 5 * sizeof(float), (const void *)(3 * sizeof(float)));
    squareMesh.vao.setEBO(squareMesh.ebo);

    /*          crosshair mesh         */
    float c = 0.002f;
    float crosshair_vertices[] = {
        -c, 0.0f,
        c, 0.0f,
        0.0f, c,
        0.0f, -c
    };
    crosshairMesh.vao.create();
    crosshairMesh.vbo.create();
    crosshairMesh.vbo.setData(sizeof(crosshair_vertices), crosshair_vertices);
    crosshairMesh.vao.addVBO(0, crosshairMesh.vbo, 2, 2 * sizeof(float), 0);

    /*          planet mesh         */
    c = 50.0f;
    float z = -100.0f;
    float planet_vertices[] = {
         c, c, z,   1.0f, 1.0f,  // right top
        c, -c, z,   1.0f, 0.0f,  // right bottom
        -c, -c, z,  0.0f, 0.0f,  // left bottom
        -c, c, z,   0.0f, 1.0f   // left top
    };

    unsigned int planet_indices[] = {
        3, 1, 0, // first triangle
        3, 2, 1  // second triangle
    };

    planetMesh.vao.create();
    planetMesh.vbo.create();
    planetMesh.ebo.create();

    planetMesh.vbo.setData(sizeof(planet_vertices), planet_vertices);
    planetMesh.vao.addVBO(0, planetMesh.vbo, 3, 5 * sizeof(float), 0);
    planetMesh.vao.addVBO(1, planetMesh.vbo, 2, 5 * sizeof(float), (const void*)(3 * sizeof(float)));
    planetMesh.vao.bind();
    planetMesh.ebo.setData(sizeof(planet_indices), planet_indices);
    planetMesh.vao.setEBO(planetMesh.ebo);

    /*          loading mesh         */
    c = 0.7;
    float loading_vertices[] = {
        c, c - 0.5f,    1.0f, 1.0f,  // right top
        c, -c + 0.4f,   1.0f, 0.0f,  // right bottom
        -c, -c + 0.4f,  0.0f, 0.0f,  // left bottom
        -c, c - 0.5f,   0.0f, 1.0f   // left top
    };

    unsigned int loading_indices[] = {
        0, 1, 3, // first triangle
        1, 2, 3  // second triangle
    };

    loadingMesh.vao.create();
    loadingMesh.vbo.create();
    loadingMesh.ebo.create();

    loadingMesh.vbo.setData(sizeof(loading_vertices), loading_vertices);
    loadingMesh.vao.addVBO(0, loadingMesh.vbo, 2, 4 * sizeof(float), 0);
    loadingMesh.vao.addVBO(1, loadingMesh.vbo, 2, 4 * sizeof(float), (const void *)(2 * sizeof(float)));
    loadingMesh.vao.bind();
    loadingMesh.ebo.setData(sizeof(loading_indices), loading_indices);
    loadingMesh.vao.setEBO(loadingMesh.ebo);

    /*          loading depth map frame buffer         */

    depthMap.create();
    depthMapFBO.create();
    depthMap.setData(shadowSize, shadowSize);
    depthMapFBO.setDepthMap(depthMap);
    for (auto& timer : gpuTimers)
        glGenQueries(static_cast<GLsizei>(timer.ids.size()), timer.ids.data());
}

namespace {
struct Frustum
{
    std::array<glm::vec4, 6> planes;

    explicit Frustum(const glm::mat4& matrix)
    {
        const auto rows = glm::transpose(matrix);
        planes = {rows[3] + rows[0], rows[3] - rows[0], rows[3] + rows[1],
                  rows[3] - rows[1], rows[3] + rows[2], rows[3] - rows[2]};
    }

    bool intersects(glm::vec3 min, glm::vec3 max) const
    {
        for (const auto& plane : planes)
        {
            const glm::vec3 far(plane.x < 0 ? min.x : max.x,
                                plane.y < 0 ? min.y : max.y,
                                plane.z < 0 ? min.z : max.z);
            if (glm::dot(glm::vec3(plane), far) + plane.w < 0) return false;
        }
        return true;
    }
};

struct BlockInstance
{
    glm::mat4 model;
    float tile;
};
}

void Renderer::beginFrame()
{
    for (auto& timer : gpuTimers)
    {
        while (timer.pending)
        {
            GLuint available = 0;
            glGetQueryObjectuiv(timer.ids[timer.first], GL_QUERY_RESULT_AVAILABLE, &available);
            if (!available) break;
            GLuint64 elapsed = 0;
            glGetQueryObjectui64v(timer.ids[timer.first], GL_QUERY_RESULT, &elapsed);
            timer.milliseconds = static_cast<float>(elapsed / 1000000.0);
            timer.first = (timer.first + 1) % timer.ids.size();
            --timer.pending;
        }
    }

    const Camera& camera = Player::GetInstance().getCamera();
    view = camera.getViewMatrix();
    projection = camera.getProjectionMatrix();
    sunPos = World::RunningWorld->getSunPosition();
    moonPos = -sunPos;
    skyColor = World::RunningWorld->getSkyColor();
    lightSpace = getLightSpaceMatrix();

    const Frustum cameraFrustum(projection * view);
    visible.clear();
    visibleFaces = 0;
    for (const auto& [coord, mesh] : chunks)
    {
        if (cameraFrustum.intersects(mesh.min, mesh.max))
        {
            visible.push_back(&mesh);
            visibleFaces += mesh.blocks.count + mesh.water.count;
        }
    }
}

void Renderer::beginGpu(GpuPass pass)
{
    auto& timer = gpuTimers[pass];
    if (timer.pending == static_cast<int>(timer.ids.size())) return;
    glBeginQuery(GL_TIME_ELAPSED, timer.ids[(timer.first + timer.pending) % timer.ids.size()]);
    timer.active = true;
}

void Renderer::endGpu(GpuPass pass)
{
    auto& timer = gpuTimers[pass];
    if (!timer.active) return;
    glEndQuery(GL_TIME_ELAPSED);
    timer.active = false;
    ++timer.pending;
}

void Renderer::drawBlocks()
{
    beginGpu(BlockPass);
    auto& shader = ShaderManager::GetInstance().getShader(ShaderManager::Square);
    auto& textures = TextureManager::GetInstance();
    const bool diving = Player::GetInstance().isDive();
    shader.bind();
    shader.setBoundMat4("view", view);
    shader.setBoundMat4("projection", projection);
    shader.setBoundInt("tex2d_count", textures.tex2d_count);
    shader.setBoundVec3("sunDir", sunPos / 100.0f);
    shader.setBoundVec3("skyColor", skyColor);
    shader.setBoundMat4("lightSpaceMatrix", lightSpace);
    shader.setBoundInt("tex", 0);
    shader.setBoundInt("shadowMap", 1);
    shader.setBoundInt("shadowQuality", shadowQuality);
    shader.setBoundVec3("diveColor", diving ? glm::vec3(0.3f, 0.5f, 0.7f) : glm::vec3(1));
    shader.setBoundFloat("density", diving ? 0.01f : 0.005f);
    shader.setBoundFloat("gradient", diving ? 8.5f : 9.5f);

    glActiveTexture(GL_TEXTURE0);
    textures.getTexture2d().bind();
    glActiveTexture(GL_TEXTURE1);
    depthMap.bind();

    glDisable(GL_BLEND);
    for (const auto* mesh : visible) drawInstances(mesh->blocks);
    glEnable(GL_BLEND);
    glBindVertexArray(0);
    shader.unbind();
    depthMap.unbind();
    glActiveTexture(GL_TEXTURE0);
    textures.getTexture2d().unbind();
    endGpu(BlockPass);
}

void Renderer::drawWater(double seconds)
{
    beginGpu(WaterPass);
    glDisable(GL_CULL_FACE);
    auto& shader = ShaderManager::GetInstance().getShader(ShaderManager::Water);
    auto& textures = TextureManager::GetInstance();
    const int frames = textures.getWaterFrameCount();
    constexpr double waterFramesPerSecond = 8.0;
    const int frame = static_cast<int>(std::fmod(seconds * waterFramesPerSecond, frames));
    shader.bind();
    shader.setBoundMat4("view", view);
    shader.setBoundMat4("projection", projection);
    shader.setBoundVec3("sunDir", sunPos / 100.0f);
    shader.setBoundVec3("skyColor", skyColor);
    shader.setBoundInt("frameIndex", frame);
    shader.setBoundInt("frameCount", frames);
    shader.setBoundInt("tex", 0);
    glActiveTexture(GL_TEXTURE0);
    textures.getWaterMap().bind();
    for (const auto* mesh : visible) drawInstances(mesh->water);
    glBindVertexArray(0);
    shader.unbind();
    textures.getWaterMap().unbind();
    glEnable(GL_CULL_FACE);
    endGpu(WaterPass);
}
void Renderer::drawCrosshair()
{
    glDisable(GL_DEPTH_TEST);
    GLShader& squareShader = ShaderManager::GetInstance().getShader(ShaderManager::Crosshair);

    squareShader.setMat4("projection", projection);
    squareShader.bind();
    crosshairMesh.vao.bind();
    glDrawArrays(GL_LINES, 0, 4);
    crosshairMesh.vao.unbind();
    squareShader.unbind();
    glEnable(GL_DEPTH_TEST);
}

void Renderer::drawPlanet()
{
    glDepthFunc(GL_LEQUAL);
    GLShader& shader = ShaderManager::GetInstance().getShader(ShaderManager::Planet);


    //setup shader uniform variable
    glm::mat4 view = glm::mat4(glm::mat3(this->view));
    shader.setMat4("view", view);
    shader.setMat4("projection", projection);
    shader.setInt("tex", 0);

    planetMesh.vao.bind();
    shader.setMat4("model", World::RunningWorld->getSunModelMatrix());
    shader.bind();

    //draw sun
    glActiveTexture(GL_TEXTURE0);
    TextureManager::GetInstance().getSunTexture().bind();
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);

    //draw moon
    shader.setMat4("model", World::RunningWorld->getMoonModelMatrix());
    shader.bind();
    glActiveTexture(GL_TEXTURE0);
    TextureManager::GetInstance().getMoonTexture().bind();
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);

    planetMesh.vao.unbind();
    shader.unbind();
    glDepthFunc(GL_LESS);
}

void Renderer::drawLoadingBackground()
{
    GLShader &shader = ShaderManager::GetInstance().getShader(ShaderManager::Texture);
    GLTexture2D &texture = TextureManager::GetInstance().getLoadingTexture();
    loadingMesh.vao.bind();
    texture.bind();
    shader.bind();
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
    shader.unbind();
    texture.unbind();
    loadingMesh.vao.unbind();
}

glm::mat4 Renderer::getLightSpaceMatrix() const
{
    const glm::vec3 player = Player::GetInstance().getCamera().position;
    const glm::vec3 toLight = (sunPos.y >= 0 ? sunPos : moonPos) / 100.0f;
    const glm::vec3 horizontal = glm::normalize(glm::cross(-toLight, glm::vec3(1, 0, 0)));
    const glm::vec3 vertical = glm::cross(horizontal, -toLight);
    const float halfSize = shadowQuality == 1 ? 72.0f : 100.0f;
    const float texel = 2.0f * halfSize / shadowSize;
    const float x = glm::dot(player, horizontal);
    const float y = glm::dot(player, vertical);
    const glm::vec3 center = player + (std::round(x / texel) * texel - x) * horizontal
                                   + (std::round(y / texel) * texel - y) * vertical;
    const auto lightView = glm::lookAt(center + toLight * 270.0f, center, vertical);
    return glm::ortho(-halfSize, halfSize, -halfSize, halfSize, 1.0f, 540.0f) * lightView;
}

void Renderer::drawDepthMap()
{
    if (!shadowQuality) return;
    beginGpu(ShadowPass);
    glViewport(0, 0, shadowSize, shadowSize);
    depthMapFBO.bind();
    glClear(GL_DEPTH_BUFFER_BIT);
    auto& shader = ShaderManager::GetInstance().getShader(ShaderManager::Depth);
    auto& textures = TextureManager::GetInstance();
    shader.bind();
    shader.setBoundMat4("lightSpaceMatrix", lightSpace);
    shader.setBoundInt("tex2d_count", textures.tex2d_count);
    shader.setBoundInt("tex", 0);
    glActiveTexture(GL_TEXTURE0);
    textures.getTexture2d().bind();
    const Frustum lightFrustum(lightSpace);
    for (const auto& [coord, mesh] : chunks)
        if (mesh.blocks.count && lightFrustum.intersects(mesh.min, mesh.max)) drawInstances(mesh.blocks);
    glBindVertexArray(0);
    textures.getTexture2d().unbind();
    shader.unbind();
    depthMapFBO.unbind();

    int width, height;
    glfwGetFramebufferSize(Application::GetApp()->getWindow()->getGlfwWindow(), &width, &height);
    glViewport(0, 0, width, height);
    endGpu(ShadowPass);
}

void Renderer::setShadowQuality(int quality)
{
    if (quality == shadowQuality) return;
    shadowQuality = quality;
    if (!quality)
    {
        gpuTimers[ShadowPass].milliseconds = 0;
        return;
    }
    const int size = quality == 1 ? 512 : 1024;
    if (size == shadowSize) return;
    shadowSize = size;
    depthMap.setData(size, size);
}

void Renderer::upload(ChunkBuffers& buffers, const void* data, GLsizei count, bool water)
{
    if (!count)
    {
        buffers.clear();
        return;
    }
    const GLsizei stride = water ? sizeof(glm::mat4) : sizeof(BlockInstance);
    if (!buffers.vao.id())
    {
        buffers.vao.create();
        buffers.instances.create();
        buffers.vao.bind();
        squareMesh.vbo.bind();
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), nullptr);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), reinterpret_cast<const void*>(3 * sizeof(float)));
        glEnableVertexAttribArray(0);
        glEnableVertexAttribArray(1);
        squareMesh.ebo.bind();
        buffers.instances.bind();
        const GLuint matrixLocation = water ? 2 : 3;
        for (GLuint col = 0; col < 4; ++col)
        {
            glVertexAttribPointer(matrixLocation + col, 4, GL_FLOAT, GL_FALSE, stride,
                                  reinterpret_cast<const void*>(col * sizeof(glm::vec4)));
            glEnableVertexAttribArray(matrixLocation + col);
            glVertexAttribDivisor(matrixLocation + col, 1);
        }
        if (!water)
        {
            glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsetof(BlockInstance, tile)));
            glEnableVertexAttribArray(2);
            glVertexAttribDivisor(2, 1);
        }
        buffers.vao.unbind();
    }
    buffers.instances.setData(static_cast<GLsizeiptr>(stride) * count, data);
    buffers.count = count;
}

void Renderer::updateChunk(ChunkCoord coord, const ChunkMesh& data)
{
    if (data.blocks.empty() && data.water.empty())
    {
        removeChunk(coord);
        return;
    }
    auto& mesh = chunks[coord];
    const glm::vec3 origin(coord.origin());
    mesh.min = origin + glm::vec3(0, data.minY, 0);
    mesh.max = origin + glm::vec3(CHUNK_X, data.maxY, CHUNK_Z);
    std::vector<BlockInstance> instances;
    instances.reserve(data.blocks.size());
    for (std::size_t i = 0; i < data.blocks.size(); ++i)
        instances.push_back({data.blocks[i], data.textures[i]});
    upload(mesh.blocks, instances.data(), static_cast<GLsizei>(instances.size()), false);
    upload(mesh.water, data.water.data(), static_cast<GLsizei>(data.water.size()), true);
}

void Renderer::drawInstances(const ChunkBuffers& buffers) const
{
    if (!buffers.count) return;
    buffers.vao.bind();
    glDrawElementsInstanced(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr, buffers.count);
}

void Renderer::ChunkBuffers::clear()
{
    if (vao.id()) vao.deleteObj();
    if (instances.id()) instances.deleteObj();
    count = 0;
}

void Renderer::removeChunk(ChunkCoord coord)
{
    const auto it = chunks.find(coord);
    if (it == chunks.end()) return;
    it->second.blocks.clear();
    it->second.water.clear();
    chunks.erase(it);
}

void Renderer::clearMeshes()
{
    while (!chunks.empty()) removeChunk(chunks.begin()->first);
    visible.clear();
    for (const auto& timer : gpuTimers)
        glDeleteQueries(static_cast<GLsizei>(timer.ids.size()), timer.ids.data());
    loadingMesh.clear();
    squareMesh.clear();
    planetMesh.clear();
    crosshairMesh.clear();
    depthMap.deleteObj();
    depthMapFBO.deleteObj();
}
