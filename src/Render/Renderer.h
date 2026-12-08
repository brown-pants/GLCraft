#ifndef __RENDERER_H__
#define __RENDERER_H__
#include "Mesh.h"
#include "../World/Chunk.h"
#include <array>

class Renderer
{
public:
    enum GpuPass { ShadowPass, BlockPass, WaterPass, GpuPassCount };
    static Renderer& GetInstance();

    void init();
    void beginFrame();
    void drawBlocks();
    void drawCrosshair();
    void drawPlanet();
    void drawWater(double seconds);
    void drawLoadingBackground();
    void drawDepthMap();
    void updateChunk(ChunkCoord coord, const ChunkMesh& data);
    void removeChunk(ChunkCoord coord);
    void clearMeshes();
    void setShadowQuality(int quality);
    int getShadowQuality() const { return shadowQuality; }
    std::size_t getSquareCount() const { return visibleFaces; }
    std::size_t getVisibleChunks() const { return visible.size(); }
    float gpuMilliseconds(GpuPass pass) const { return gpuTimers[pass].milliseconds; }

private:
    struct ChunkBuffers
    {
        GLVertexArray vao;
        GLVertexBuffer instances;
        GLsizei count = 0;
        void clear();
    };
    struct ChunkRenderMesh
    {
        ChunkBuffers blocks;
        ChunkBuffers water;
        glm::vec3 min, max;
    };
    struct GpuTimer
    {
        std::array<GLuint, 4> ids{};
        int first = 0, pending = 0;
        bool active = false;
        float milliseconds = 0;
    };

    void upload(ChunkBuffers& buffers, const void* data, GLsizei count, bool water);
    void drawInstances(const ChunkBuffers& buffers) const;
    void beginGpu(GpuPass pass);
    void endGpu(GpuPass pass);
    glm::mat4 getLightSpaceMatrix() const;

    Mesh loadingMesh;
    Mesh squareMesh;
    Mesh planetMesh;
    Mesh crosshairMesh;
    GLDepthMap depthMap;
    GLFrameBuffer depthMapFBO;
    int shadowQuality = 2;
    int shadowSize = 1024;
    glm::mat4 lightSpace{1};
    glm::mat4 view{1}, projection{1};
    glm::vec3 sunPos{0}, moonPos{0}, skyColor{0};
    std::unordered_map<ChunkCoord, ChunkRenderMesh, ChunkCoord::Hash> chunks;
    std::vector<const ChunkRenderMesh*> visible;
    std::size_t visibleFaces = 0;
    std::array<GpuTimer, GpuPassCount> gpuTimers;
};
#endif
