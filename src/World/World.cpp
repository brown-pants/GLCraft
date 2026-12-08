#include "World.h"
#include "../Application/Application.h"
#include "../Render/Renderer.h"
#include "../Player/Player.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace {
constexpr int loadDistance = 250;
constexpr int unloadDistance = 300;
constexpr std::size_t maxJobs = 6;
constexpr int maxResultsPerFrame = 4;
constexpr int maxUnloadsPerFrame = 8;
constexpr int waterCellsPerTick = 24;
const std::array<ChunkCoord, 4> offsets = {{{-1, 0}, {1, 0}, {0, -1}, {0, 1}}};
const std::array<Chunk::Side, 4> opposite = {{Chunk::Right, Chunk::Left, Chunk::Front, Chunk::Back}};
using Clock = std::chrono::steady_clock;

float milliseconds(Clock::time_point begin)
{
    return std::chrono::duration<float, std::milli>(Clock::now() - begin).count();
}

ChunkCoord neighbor(ChunkCoord coord, int side)
{
    return {coord.x + offsets[side].x, coord.z + offsets[side].z};
}

std::int64_t distanceSquared(ChunkCoord lhs, ChunkCoord rhs)
{
    const auto x = (static_cast<std::int64_t>(lhs.x) - rhs.x) * CHUNK_X;
    const auto z = (static_cast<std::int64_t>(lhs.z) - rhs.z) * CHUNK_Z;
    return x * x + z * z;
}

bool solid(int type)
{
    return type != -1 && type != Air && type != Water;
}
}

World* World::RunningWorld = nullptr;

World::World() { RunningWorld = this; }

World::~World()
{
    stop();
    RunningWorld = nullptr;
}

void World::init(glm::vec3 playerPos, float angle, std::deque<glm::ivec3> water)
{
    sunRotateAngle = std::fmod(angle + 360.0f, 360.0f);
    flowingWater = std::move(water);
    const glm::ivec3 cell(glm::floor(playerPos));
    spawnCenter = ChunkCoord::fromBlock(cell.x, cell.z);
    worker = std::thread(&World::work, this);
}

void World::stop()
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        stopping = true;
        jobs.clear();
    }
    wake.notify_one();
    if (worker.joinable()) worker.join();
}

bool World::ready() const
{
    const auto it = chunks.find(spawnCenter);
    return it != chunks.end() && it->second.uploadedRevision != 0;
}

void World::stream(const glm::vec3& position)
{
    const glm::ivec3 cell(glm::floor(position));
    const auto center = ChunkCoord::fromBlock(cell.x, cell.z);
    if (!streamCenter || *streamCenter != center)
        refreshTargets(center);

    for (int i = 0; i < maxUnloadsPerFrame && !unloadTargets.empty(); ++i)
    {
        const auto coord = unloadTargets.front();
        unloadTargets.pop_front();
        chunks.erase(coord);
        dirty.erase(coord);
        invalidateNeighbors(coord);
        Renderer::GetInstance().removeChunk(coord);
    }
    uploadMs = 0;
    applyResults();
    schedule();
}

void World::refreshTargets(ChunkCoord center)
{
    streamCenter = center;
    std::vector<ChunkCoord> targets;
    constexpr int radius = loadDistance / CHUNK_X;
    for (int z = -radius; z <= radius; ++z)
    {
        for (int x = -radius; x <= radius; ++x)
        {
            const ChunkCoord coord{center.x + x, center.z + z};
            if (distanceSquared(coord, center) <= loadDistance * loadDistance &&
                chunks.find(coord) == chunks.end() && generating.find(coord) == generating.end())
                targets.push_back(coord);
        }
    }
    std::stable_sort(targets.begin(), targets.end(), [center](auto lhs, auto rhs) {
        return distanceSquared(lhs, center) < distanceSquared(rhs, center);
    });
    loadTargets.assign(targets.begin(), targets.end());
    unloadTargets.clear();
    for (const auto& entry : chunks)
        if (distanceSquared(entry.first, center) > unloadDistance * unloadDistance)
            unloadTargets.push_back(entry.first);
}

void World::invalidate(ChunkCoord coord)
{
    const auto it = chunks.find(coord);
    if (it == chunks.end()) return;
    it->second.revision = ++nextRevision;
    dirty.insert(coord);
}

void World::invalidateNeighbors(ChunkCoord coord)
{
    for (int side = 0; side < 4; ++side)
        invalidate(neighbor(coord, side));
}

void World::applyResults()
{
    for (int i = 0; i < maxResultsPerFrame; ++i)
    {
        Result result;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (results.empty()) break;
            result = std::move(results.front());
            results.pop_front();
        }
        --outstanding;
        if (result.chunk)
        {
            lastGenerationMs = result.elapsedMs;
            generating.erase(result.coord);
            if (distanceSquared(result.coord, *streamCenter) > unloadDistance * unloadDistance) continue;
            Region& region = chunks[result.coord];
            region.chunk = std::move(result.chunk);
            invalidate(result.coord);
            invalidateNeighbors(result.coord);
        }
        else
        {
            lastMeshMs = result.elapsedMs;
            const auto it = chunks.find(result.coord);
            if (it == chunks.end()) continue;
            Region& region = it->second;
            // A reloaded region may already own a newer job for the same coordinates.
            if (region.meshJobRevision != result.revision) continue;
            region.meshing = false;
            if (region.revision != result.revision) continue;
            const auto begin = Clock::now();
            Renderer::GetInstance().updateChunk(result.coord, result.mesh);
            uploadMs += milliseconds(begin);
            region.uploadedRevision = result.revision;
        }
    }
}

void World::schedule()
{
    while (outstanding < maxJobs)
    {
        auto selected = dirty.end();
        std::int64_t bestDistance = unloadDistance * unloadDistance + 1;
        for (auto it = dirty.begin(); it != dirty.end(); ++it)
        {
            const Region& region = chunks.at(*it);
            if (region.meshing) continue;
            const auto distance = distanceSquared(*it, *streamCenter);
            if (distance < bestDistance)
            {
                selected = it;
                bestDistance = distance;
            }
        }
        Job job;
        if (selected != dirty.end())
        {
            job.coord = *selected;
            dirty.erase(selected);
            Region& region = chunks.at(job.coord);
            job.revision = region.revision;
            job.chunk = std::make_unique<Chunk>(*region.chunk);
            job.borders = std::make_unique<Chunk::Borders>();
            for (int side = 0; side < 4; ++side)
            {
                const auto it = chunks.find(neighbor(job.coord, side));
                if (it != chunks.end())
                    (*job.borders)[side] = it->second.chunk->border(opposite[side]);
            }
            region.meshing = true;
            region.meshJobRevision = job.revision;
        }
        else if (!loadTargets.empty())
        {
            job.coord = loadTargets.front();
            loadTargets.pop_front();
            generating.insert(job.coord);
            job.edits = Application::GetApp()->chunkEdits(job.coord);
        }
        else break;

        {
            std::lock_guard<std::mutex> lock(mutex);
            if (job.chunk) jobs.push_front(std::move(job));
            else jobs.push_back(std::move(job));
        }
        ++outstanding;
        wake.notify_one();
    }
}

void World::work()
{
    for (;;)
    {
        Job job;
        {
            std::unique_lock<std::mutex> lock(mutex);
            wake.wait(lock, [this] { return stopping || !jobs.empty(); });
            if (stopping) return;
            job = std::move(jobs.front());
            jobs.pop_front();
        }
        Result result;
        result.coord = job.coord;
        result.revision = job.revision;
        const auto begin = Clock::now();
        if (job.chunk)
            result.mesh = job.chunk->buildMesh(*job.borders);
        else
        {
            result.chunk = std::make_unique<Chunk>(job.coord);
            result.chunk->generate(job.edits);
        }
        result.elapsedMs = milliseconds(begin);
        std::lock_guard<std::mutex> lock(mutex);
        if (!stopping) results.push_back(std::move(result));
    }
}

int World::getBlock(glm::ivec3 cell) const
{
    if (cell.y < 0 || cell.y >= CHUNK_Y) return Air;
    const auto coord = ChunkCoord::fromBlock(cell.x, cell.z);
    const auto it = chunks.find(coord);
    if (it == chunks.end()) return -1;
    const auto local = cell - coord.origin();
    return it->second.chunk->get(local.x, local.y, local.z);
}

bool World::setBlock(glm::ivec3 cell, Block_Type type)
{
    if (cell.y < 0 || cell.y >= CHUNK_Y) return false;
    const auto coord = ChunkCoord::fromBlock(cell.x, cell.z);
    const auto it = chunks.find(coord);
    if (it == chunks.end()) return false;
    const auto local = cell - coord.origin();
    auto& chunk = *it->second.chunk;
    if (chunk.get(local.x, local.y, local.z) == type) return false;
    chunk.set(local.x, local.y, local.z, type);
    Application::GetApp()->changeBlock(coord, local, type);
    invalidate(coord);
    if (local.x == 0) invalidate(neighbor(coord, Chunk::Left));
    if (local.x == CHUNK_X - 1) invalidate(neighbor(coord, Chunk::Right));
    if (local.z == 0) invalidate(neighbor(coord, Chunk::Back));
    if (local.z == CHUNK_Z - 1) invalidate(neighbor(coord, Chunk::Front));
    return true;
}

bool World::dig(glm::ivec3 cell)
{
    if (!solid(getBlock(cell))) return false;
    if (cell.y == SEA_HORIZON)
    {
        for (const auto& delta : offsets)
        {
            if (getBlock(cell + glm::ivec3(delta.x, 0, delta.z)) != Water) continue;
            if (!setBlock(cell, Water)) return false;
            flowingWater.push_back(cell);
            return true;
        }
    }
    return setBlock(cell, Air);
}

bool World::put(glm::ivec3 cell, Block_Type type)
{
    const int previous = getBlock(cell);
    if (previous != Air && previous != Water) return false;
    const auto& info = Player::GetInstance().getInfo();
    if (info.physical)
    {
        const glm::vec3 position = info.position;
        const glm::vec3 start = position - glm::vec3(info.width, 0, info.width);
        const glm::vec3 end = position + glm::vec3(info.width, info.height, info.width);
        const glm::vec3 block(cell);
        if (glm::all(glm::lessThan(start, block + 1.0f)) && glm::all(glm::greaterThan(end, block)))
            return false;
    }
    return setBlock(cell, type);
}

bool World::physicalTest(glm::vec3 pos, float height) const
{
    const glm::ivec3 first(glm::floor(pos));
    const auto coord = ChunkCoord::fromBlock(first.x, first.z);
    const auto it = chunks.find(coord);
    if (it == chunks.end()) return true;
    const auto local = first - coord.origin();
    const int top = static_cast<int>(std::floor(pos.y + height));
    for (int y = first.y; y <= top; ++y)
        if (solid(it->second.chunk->get(local.x, y, local.z))) return true;
    return false;
}

void World::updateFlowWater()
{
    const auto count = std::min(flowingWater.size(), static_cast<std::size_t>(waterCellsPerTick));
    for (std::size_t i = 0; i < count; ++i)
    {
        const glm::ivec3 cell = flowingWater.front();
        flowingWater.pop_front();
        const int current = getBlock(cell);
        if (current != Water && current != -1) continue;
        bool waitingForChunk = current == -1;
        if (current == Water)
        {
            for (const auto& delta : offsets)
            {
                const glm::ivec3 next = cell + glm::ivec3(delta.x, 0, delta.z);
                const int type = getBlock(next);
                if (type == -1) waitingForChunk = true;
                else if (type == Air && setBlock(next, Water)) flowingWater.push_back(next);
            }
        }
        if (waitingForChunk) flowingWater.push_back(cell);
    }
}

void World::updatePlanet(float seconds)
{
    sunRotateAngle = std::fmod(sunRotateAngle + 2.5f * seconds, 360.0f);
}

glm::mat4 World::getSunModelMatrix() const
{
    return glm::rotate(glm::mat4(1), glm::radians(sunRotateAngle), glm::vec3(1, 0, 0));
}

glm::mat4 World::getMoonModelMatrix() const
{
    return glm::rotate(glm::mat4(1), glm::radians(sunRotateAngle + 180), glm::vec3(1, 0, 0));
}

glm::vec3 World::getSunPosition() const { return glm::vec3(getSunModelMatrix()[2]) * -100.0f; }
glm::vec3 World::getMoonPosition() const { return -getSunPosition(); }

glm::vec3 World::getSkyColor() const
{
    return glm::vec3(0.5f, 0.8f, 1.0f) * (std::max(0.0f, getSunPosition().y) / 100.0f);
}
