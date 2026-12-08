#ifndef __APPLICATION_H__
#define __APPLICATION_H__
#include "Window.h"
#include "../World/World.h"
#include <SQLiteCpp/SQLiteCpp.h>
#include <array>
#include <atomic>
#include <future>
#include <string>

class Application
{
public:
    Application(int argc, char* argv[]);
    ~Application();
    int run();
    void changeBlock(ChunkCoord coord, glm::ivec3 local, Block_Type type);
    Chunk::Edits chunkEdits(ChunkCoord coord) const;
    Window* getWindow() const { return window.get(); }
    static Application* GetApp() { return app; }

private:
    using ChunkChanges = std::unordered_map<ChunkCoord, Chunk::Edits, ChunkCoord::Hash>;
    static Application* app;
    std::unique_ptr<Window> window;
    std::unique_ptr<World> world;
    std::unique_ptr<SQLite::Database> curDB;
    std::future<bool> loadFuture;
    bool loaded = false;
    bool vsync = true;

    ChunkChanges changedBlocks;
    ChunkChanges pendingChanges;
    std::thread saveThread;
    std::mutex saveMutex;
    std::condition_variable saveWake;
    bool stopSaving = false;
    std::atomic<float> saveMs{0};
    std::atomic<bool> saveFailed{false};

    std::array<float, 600> frameTimes{};
    std::size_t frameCount = 0, frameCursor = 0;
    float statsElapsed = 0, p95 = 0, p99 = 0, worst = 0;
    float simulationMs = 0, streamingMs = 0, renderMs = 0, swapMs = 0;

    std::string menu();
    std::string newWorld();
    std::string chooseWorld(const std::vector<std::string>& worlds);
    void clearScreen();
    std::vector<std::string> getNonHiddenFiles(const std::string& directory);
    bool createWorld(const std::string& name, int seed);
    bool loadWorld(const std::string& name);
    bool saveGameInfo();
    void savePendingChanges();
    void finishSaving();
    void recordFrame(float seconds);
    void InitImGui();
    void renderImGui();
};
#endif
