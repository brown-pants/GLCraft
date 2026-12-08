#ifndef __WORLD_H__
#define __WORLD_H__

#include "Chunk.h"
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_set>
#include <glm/gtc/matrix_transform.hpp>

class World
{
public:
    World();
    ~World();

    void init(glm::vec3 playerPos, float sunAngle, std::deque<glm::ivec3> flowingWater);
    void stream(const glm::vec3& position);
    void stop();
    bool ready() const;

    bool dig(glm::ivec3 cell);
    bool put(glm::ivec3 cell, Block_Type type);
    int getBlock(glm::ivec3 cell) const;
    bool physicalTest(glm::vec3 pos, float height) const;
    void updateFlowWater();
    const std::deque<glm::ivec3>& getFlowingWater() const { return flowingWater; }

    void updatePlanet(float seconds);
    glm::mat4 getSunModelMatrix() const;
    glm::mat4 getMoonModelMatrix() const;
    glm::vec3 getSunPosition() const;
    glm::vec3 getMoonPosition() const;
    glm::vec3 getSkyColor() const;
    float& sunAngle() { return sunRotateAngle; }

    float meshMilliseconds() const { return lastMeshMs; }
    float generationMilliseconds() const { return lastGenerationMs; }
    float uploadMilliseconds() const { return uploadMs; }
    std::size_t loadedChunks() const { return chunks.size(); }
    std::size_t pendingWater() const { return flowingWater.size(); }

    static World* RunningWorld;

private:
    struct Region
    {
        std::unique_ptr<Chunk> chunk;
        std::uint64_t revision = 0;
        std::uint64_t uploadedRevision = 0;
        std::uint64_t meshJobRevision = 0;
        bool meshing = false;
    };

    struct Job
    {
        ChunkCoord coord;
        std::uint64_t revision = 0;
        Chunk::Edits edits;
        std::unique_ptr<Chunk> chunk;
        std::unique_ptr<Chunk::Borders> borders;
    };

    struct Result
    {
        ChunkCoord coord;
        std::uint64_t revision = 0;
        std::unique_ptr<Chunk> chunk;
        ChunkMesh mesh;
        float elapsedMs = 0;
    };

    bool setBlock(glm::ivec3 cell, Block_Type type);
    void invalidate(ChunkCoord coord);
    void invalidateNeighbors(ChunkCoord coord);
    void refreshTargets(ChunkCoord center);
    void applyResults();
    void schedule();
    void work();

    std::unordered_map<ChunkCoord, Region, ChunkCoord::Hash> chunks;
    std::unordered_set<ChunkCoord, ChunkCoord::Hash> generating;
    std::unordered_set<ChunkCoord, ChunkCoord::Hash> dirty;
    std::deque<ChunkCoord> loadTargets;
    std::deque<ChunkCoord> unloadTargets;
    std::optional<ChunkCoord> streamCenter;
    ChunkCoord spawnCenter;
    std::uint64_t nextRevision = 0;
    std::size_t outstanding = 0;
    float lastMeshMs = 0, lastGenerationMs = 0, uploadMs = 0;

    std::thread worker;
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Job> jobs;
    std::deque<Result> results;
    bool stopping = false;

    float sunRotateAngle = 0;
    std::deque<glm::ivec3> flowingWater;
};

#endif
