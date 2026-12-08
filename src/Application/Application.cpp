#include "Application.h"
#include "../Resource/TextureManager.h"
#include "../Resource/ShaderManager.h"
#include "../Render/Renderer.h"
#include "../Player/Player.h"
#include "../Player/Controller.h"
#include "../Math/Noise/PerlinNoise.h"
#include "../Math/FixedStep.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <ImGui/imgui.h>
#include <ImGui/imgui_impl_glfw.h>
#include <ImGui/imgui_impl_opengl3.h>

namespace {
using Clock = std::chrono::steady_clock;
float elapsedMs(Clock::time_point start)
{
    return std::chrono::duration<float, std::milli>(Clock::now() - start).count();
}
}

Application* Application::app = nullptr;

Application::Application(int, char*[])
{
    app = this;
    const std::string worldName = menu();
    window = std::make_unique<Window>(1600, 1000, "GLCraft");
    world = std::make_unique<World>();
    TextureManager::GetInstance().LoadTextures();
    ShaderManager::GetInstance().LoadShaders();
    Renderer::GetInstance().init();
    InitImGui();

    loadFuture = std::async(std::launch::async, [this, worldName] { return loadWorld(worldName); });
}

Application::~Application()
{
    if (loadFuture.valid()) loadFuture.wait();
    finishSaving();
    world->stop();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    Renderer::GetInstance().clearMeshes();
    app = nullptr;
}

int Application::run()
{
    auto& player = Player::GetInstance();
    auto& renderer = Renderer::GetInstance();
    auto* handle = window->getGlfwWindow();
    const auto start = Clock::now();
    auto previous = start;
    FixedStep physics(1.0 / 120.0, 8);
    FixedStep water(1.0 / 10.0, 2);
    bool enterWorld = false, previousJump = false, pendingJump = false;

    while (!window->shouldClose())
    {
        const auto now = Clock::now();
        const double seconds = std::chrono::duration<double>(now - previous).count();
        previous = now;
        glfwPollEvents();
        if (window->shouldClose()) break;

        int width, height;
        glfwGetFramebufferSize(handle, &width, &height);
        if (width <= 0 || height <= 0)
        {
            glfwWaitEventsTimeout(0.05);
            previous = Clock::now();
            continue;
        }
        glViewport(0, 0, width, height);
        if (!loaded)
        {
            if (loadFuture.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            {
                glClearColor(0.5f, 0.8f, 1.0f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);
                renderer.drawLoadingBackground();
                glfwSwapBuffers(handle);
                continue;
            }
            loaded = loadFuture.get();
            if (!loaded) return 1;
            saveThread = std::thread(&Application::savePendingChanges, this);
        }
        player.getCamera().aspect = static_cast<float>(width) / height;

        const auto streaming = Clock::now();
        world->stream(player.getInfo().position);
        streamingMs = elapsedMs(streaming);
        if (!world->ready())
        {
            glClearColor(0.5f, 0.8f, 1.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            renderer.drawLoadingBackground();
            glfwSwapBuffers(handle);
            continue;
        }
        if (!enterWorld)
        {
            window->setMouseMoveEvent(Controller::MouseMove);
            window->setMousePressEvent(Controller::MousePress);
            window->setScrollEvent(Controller::scrollWheel);
            enterWorld = true;
        }
        else recordFrame(static_cast<float>(seconds));

        const auto simulation = Clock::now();
        const int directions = Controller::KeyListen(handle);
        const bool jumpHeld = glfwGetKey(handle, GLFW_KEY_SPACE) == GLFW_PRESS;
        pendingJump = pendingJump || (jumpHeld && !previousJump);
        previousJump = jumpHeld;
        physics.advance(seconds, [&](float dt) {
            player.simulate(directions, pendingJump, jumpHeld, dt);
            pendingJump = false;
        });
        water.advance(seconds, [&](float) { world->updateFlowWater(); });
        world->updatePlanet(static_cast<float>(seconds));
        player.present(physics.alpha());
        simulationMs = elapsedMs(simulation);

        const auto rendering = Clock::now();
        const glm::vec3 sky = world->getSkyColor();
        glClearColor(sky.r, sky.g, sky.b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_CULL_FACE);
        renderer.beginFrame();
        renderer.drawDepthMap();
        renderer.drawBlocks();
        renderer.drawPlanet();
        renderer.drawWater(std::chrono::duration<double>(now - start).count());
        renderer.drawCrosshair();
        renderImGui();
        renderMs = elapsedMs(rendering);

        const auto swapping = Clock::now();
        glfwSwapBuffers(handle);
        swapMs = elapsedMs(swapping);
    }
    if (!loaded) return 0;
    world->stop();
    finishSaving();
    return saveFailed.load() || !saveGameInfo() ? 1 : 0;
}

void Application::recordFrame(float seconds)
{
    frameTimes[frameCursor] = seconds * 1000.0f;
    frameCursor = (frameCursor + 1) % frameTimes.size();
    frameCount = std::min(frameCount + 1, frameTimes.size());
    statsElapsed += seconds;
    if (statsElapsed < 0.5f) return;
    statsElapsed = 0;
    auto sorted = frameTimes;
    std::sort(sorted.begin(), sorted.begin() + frameCount);
    p95 = sorted[static_cast<std::size_t>(std::ceil(frameCount * 0.95)) - 1];
    p99 = sorted[static_cast<std::size_t>(std::ceil(frameCount * 0.99)) - 1];
    worst = sorted[frameCount - 1];
}

void Application::changeBlock(ChunkCoord coord, glm::ivec3 local, Block_Type type)
{
    const int cell = Chunk::index(local.x, local.y, local.z);
    changedBlocks[coord][cell] = type;
    {
        std::lock_guard<std::mutex> lock(saveMutex);
        pendingChanges[coord][cell] = type;
    }
    saveWake.notify_one();
}

Chunk::Edits Application::chunkEdits(ChunkCoord coord) const
{
    const auto it = changedBlocks.find(coord);
    return it == changedBlocks.end() ? Chunk::Edits{} : it->second;
}

void Application::savePendingChanges()
{
    using namespace std::chrono_literals;
    for (;;)
    {
        ChunkChanges batch;
        {
            std::unique_lock<std::mutex> lock(saveMutex);
            saveWake.wait(lock, [&] { return stopSaving || !pendingChanges.empty(); });
            if (!stopSaving) saveWake.wait_for(lock, 100ms, [&] { return stopSaving; });
            if (pendingChanges.empty()) return;
            batch.swap(pendingChanges);
        }

        const auto start = Clock::now();
        try
        {
            SQLite::Transaction transaction(*curDB);
            SQLite::Statement upsert(*curDB,
                "INSERT OR REPLACE INTO change (chunk_x, chunk_z, block_x, block_y, block_z, block_type) "
                "VALUES (?, ?, ?, ?, ?, ?)");
            for (const auto& [coord, edits] : batch)
            {
                const auto origin = coord.origin();
                for (const auto& [cell, type] : edits)
                {
                    upsert.bind(1, origin.x);
                    upsert.bind(2, origin.z);
                    upsert.bind(3, (cell / CHUNK_Z) % CHUNK_X);
                    upsert.bind(4, cell / (CHUNK_X * CHUNK_Z));
                    upsert.bind(5, cell % CHUNK_Z);
                    upsert.bind(6, static_cast<int>(type));
                    upsert.exec();
                    upsert.reset();
                }
            }
            transaction.commit();
            saveFailed.store(false);
        }
        catch (const std::exception& error)
        {
            if (!saveFailed.exchange(true)) std::cerr << "Block save failed: " << error.what() << '\n';
            std::unique_lock<std::mutex> lock(saveMutex);
            for (const auto& [coord, edits] : batch)
                pendingChanges[coord].insert(edits.begin(), edits.end());
            if (stopSaving)
            {
                std::cerr << "Pending changes could not be saved: " << error.what() << '\n';
                return;
            }
            saveWake.wait_for(lock, 1s, [&] { return stopSaving; });
        }
        saveMs.store(elapsedMs(start));
    }
}

void Application::finishSaving()
{
    {
        std::lock_guard<std::mutex> lock(saveMutex);
        stopSaving = true;
    }
    saveWake.notify_one();
    if (saveThread.joinable()) saveThread.join();
}
std::string Application::menu()
{
	clearScreen();
	std::filesystem::create_directory("worlds");
	std::cout << "Hello GLCraft!" << std::endl;
	std::cout << "  1. new world" << std::endl;
	std::cout << "  2. old world" << std::endl;
	std::string cmd;
	while (true)
	{
		std::cout << "Input(1/2): ";
		std::cin >> cmd;
		if (cmd == "1")
		{
			clearScreen();
			std::cout << "Create a new world" << std::endl;
			return newWorld();
		}
		else if (cmd == "2")
		{
			auto worlds = getNonHiddenFiles("worlds");
			if (worlds.empty())
			{
				std::cout << "Please create a world." << std::endl;
				continue;
			}
			return chooseWorld(worlds);
		}
		else
		{
			std::cout << "invaild input" << std::endl;
		}
	}

}

std::string Application::newWorld()
{
	while (true)
	{
		std::string name;
		int seed;
		std::cout << "Input(world name): ";
		std::cin >> name;
		auto worlds = getNonHiddenFiles("worlds");
		if (std::find(worlds.begin(), worlds.end(), name) != worlds.end())
		{
			std::cout << "repeat." << std::endl;
			continue;
		}
		std::cout << "Input(seed): ";
		std::cin >> seed;
		if (createWorld(name, seed))
		{
			std::cout << "successful" << std::endl;
			return name;
		}
		else
		{
			continue;
		}
		break;
	}
	return "";
}

std::string Application::chooseWorld(const std::vector<std::string> &worlds)
{
	clearScreen();
	std::cout << "worlds:" << std::endl;
	for (int i = 0; i < worlds.size(); i ++)
	{
		std::cout << "  " << i + 1 << ". " << worlds[i] << std::endl;
	}
	std::string id;
	int worldId;
	while (true)
	{
		std::cout << "Input(world id): ";
		std::cin >> id;
		try {
        	int worldId = std::stoi(id);
			if (worldId <= 0 || worldId > worlds.size())
			{
				std::cout << "invaild input" << std::endl;
				continue;
			}
			return worlds[worldId - 1];
		} catch (const std::invalid_argument&) {
			std::cout << "invaild input" << std::endl;
			continue;
		} catch (const std::out_of_range&) {
			std::cout << "invaild input" << std::endl;
			continue;
		}
	}
}

void Application::clearScreen()
{
#if defined(__WIN32)
	system("cls");
#else
	system("clear");
#endif
}

std::vector<std::string> Application::getNonHiddenFiles(const std::string& directory)
{
	std::vector<std::string> result;

	try {
		for (const auto& entry : std::filesystem::directory_iterator(directory)) {
			if (entry.is_regular_file()) {
				std::string filename = entry.path().filename().string();

				// 检查是否为隐藏文件
				if (!filename.empty() && filename[0] != '.') {
					result.push_back(filename);
				}
			}
		}
	} catch (const std::filesystem::filesystem_error& e) {
		std::cerr << "Error accessing directory: " << e.what() << std::endl;
	}

	std::sort(result.begin(), result.end());
	return result;
}

bool Application::createWorld(const std::string &name, int seed)
{
 	try {
        SQLite::Database db("worlds/" + name, SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE);
        db.exec("CREATE TABLE IF NOT EXISTS info ("
                "seed INTEGER, "
				"sunAngle REAL, "
                "position_x REAL, "
                "position_y REAL, "
                "position_z REAL, "
                "front_x REAL, "
                "front_y REAL, "
                "front_z REAL)");

		db.exec("CREATE TABLE IF NOT EXISTS change ("
				"chunk_x INTEGER, "
				"chunk_z INTEGER, "
				"block_x INTEGER, "
				"block_y INTEGER, "
				"block_z INTEGER, "
				"block_type INTEGER, "
				"PRIMARY KEY (chunk_x, chunk_z, block_x, block_y, block_z))");

		db.exec("CREATE TABLE IF NOT EXISTS flowing_water ("
				"x INTEGER, "
				"y INTEGER, "
				"z INTEGER, "
				"sign INTEGER)");

		SQLite::Statement insert(db,
            "INSERT INTO info (seed, sunAngle, position_x, position_y, position_z, "
            "front_x, front_y, front_z) VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
        insert.bind(1, seed);
        insert.bind(2, 0.0);
        insert.bind(3, 0.0);
        insert.bind(4, 256.0);
        insert.bind(5, 0.0);
        insert.bind(6, 0.0);
        insert.bind(7, 0.0);
        insert.bind(8, -1.0);
        insert.exec();
    } catch (const std::exception& e) {
        std::cerr << "SQLite exception: " << e.what() << std::endl;
        return false;
    }

    return true;
}

bool Application::loadWorld(const std::string& name)
{
    try
    {
        curDB = std::make_unique<SQLite::Database>("worlds/" + name, SQLite::OPEN_READWRITE, 1000);
        SQLite::Statement infoQuery(*curDB,
            "SELECT seed, sunAngle, position_x, position_y, position_z, front_x, front_y, front_z FROM info");
        if (!infoQuery.executeStep()) return false;
        const int seed = infoQuery.getColumn(0);
        const double angle = infoQuery.getColumn(1);
        Player::PlayerInfo info;
        info.position = glm::vec3(infoQuery.getColumn(2).getDouble(), infoQuery.getColumn(3).getDouble(), infoQuery.getColumn(4).getDouble());
        info.front = glm::vec3(infoQuery.getColumn(5).getDouble(), infoQuery.getColumn(6).getDouble(), infoQuery.getColumn(7).getDouble());
        Player::GetInstance().init(info);
        PerlinNoise::Init(seed);

        SQLite::Statement changes(*curDB, "SELECT chunk_x, chunk_z, block_x, block_y, block_z, block_type FROM change");
        while (changes.executeStep())
        {
            const auto coord = ChunkCoord::fromBlock(changes.getColumn(0), changes.getColumn(1));
            const int x = changes.getColumn(2), y = changes.getColumn(3), z = changes.getColumn(4);
            const int type = changes.getColumn(5);
            if (x < 0 || x >= CHUNK_X || y < 0 || y >= CHUNK_Y || z < 0 || z >= CHUNK_Z ||
                type < 0 || type >= BLOCK_TYPE_NUM) continue;
            changedBlocks[coord][Chunk::index(x, y, z)] = static_cast<Block_Type>(type);
        }

        SQLite::Statement waterQuery(*curDB, "SELECT x, y, z FROM flowing_water ORDER BY rowid");
        std::deque<glm::ivec3> water;
        while (waterQuery.executeStep())
            water.emplace_back(waterQuery.getColumn(0).getInt(), waterQuery.getColumn(1).getInt(), waterQuery.getColumn(2).getInt());
        world->init(info.position, static_cast<float>(angle), std::move(water));
        return true;
    }
    catch (const std::exception& error)
    {
        std::cerr << "World load failed: " << error.what() << '\n';
        return false;
    }
}

bool Application::saveGameInfo()
{
    try
    {
        SQLite::Transaction transaction(*curDB);
        SQLite::Statement update(*curDB,
            "UPDATE info SET sunAngle = ?, position_x = ?, position_y = ?, position_z = ?, "
            "front_x = ?, front_y = ?, front_z = ?");
        const auto& info = Player::GetInstance().getInfo();
        update.bind(1, world->sunAngle());
        update.bind(2, info.position.x);
        update.bind(3, info.position.y);
        update.bind(4, info.position.z);
        update.bind(5, info.front.x);
        update.bind(6, info.front.y);
        update.bind(7, info.front.z);
        update.exec();
        curDB->exec("DELETE FROM flowing_water");
        SQLite::Statement insert(*curDB, "INSERT INTO flowing_water(x, y, z, sign) VALUES(?, ?, ?, ?)");
        bool first = true;
        for (const auto& cell : world->getFlowingWater())
        {
            insert.bind(1, cell.x);
            insert.bind(2, cell.y);
            insert.bind(3, cell.z);
            insert.bind(4, first ? 1 : 0);
            insert.exec();
            insert.reset();
            first = false;
        }
        transaction.commit();
        return true;
    }
    catch (const std::exception& error)
    {
        std::cerr << "World state could not be saved: " << error.what() << '\n';
        return false;
    }
}
void Application::InitImGui()
{
	// 1. 创建上下文
    ImGui::CreateContext();

    // 2. 设置样式（可选）
    ImGui::StyleColorsDark();

    // 3. 初始化平台后端
    if (!ImGui_ImplGlfw_InitForOpenGL(window->getGlfwWindow(), true)) {
        ImGui::DestroyContext();
        throw std::runtime_error("Failed to initialize ImGui GLFW backend");
    }

    // 4. 初始化渲染后端
    if (!ImGui_ImplOpenGL3_Init("#version 330")) {
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        throw std::runtime_error("Failed to initialize ImGui OpenGL3 backend");
    }

    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->AddFontDefault();
    io.FontGlobalScale = 1.5f; // 全局字体缩放
}

void Application::renderImGui()
{
	ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

	const glm::vec3 &playerPos = Player::GetInstance().getInfo().position;

    // 构建UI
    ImGui::Begin("GLCraft Menu");
	ImGui::Text("Press the \"ctrl\" to release the mouse.");
    ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
    ImGui::Text("P95 %.2f ms | P99 %.2f ms | Max %.2f ms", p95, p99, worst);
    if (frameCount) ImGui::PlotLines("Frame time (ms)", frameTimes.data(), static_cast<int>(frameCount),
                     frameCount == frameTimes.size() ? static_cast<int>(frameCursor) : 0,
                     nullptr, 0.0f, 50.0f, ImVec2(0, 44));
    ImGui::Text("CPU last frame (ms) sim %.2f | stream %.2f | draw %.2f | swap %.2f",
                simulationMs, streamingMs, renderMs, swapMs);
    ImGui::Text("Last jobs (ms) terrain %.2f | mesh %.2f | upload %.2f | save %.2f",
                world->generationMilliseconds(), world->meshMilliseconds(), world->uploadMilliseconds(), saveMs.load());
    auto& renderer = Renderer::GetInstance();
    ImGui::Text("GPU latest (ms) shadow %.2f | blocks %.2f | water %.2f",
                renderer.getShadowQuality() ? renderer.gpuMilliseconds(Renderer::ShadowPass) : 0.0f,
                renderer.gpuMilliseconds(Renderer::BlockPass), renderer.gpuMilliseconds(Renderer::WaterPass));
    ImGui::Text("Visible chunks %zu / %zu | quads %zu | queued water %zu",
                renderer.getVisibleChunks(), world->loadedChunks(), renderer.getSquareCount(), world->pendingWater());
    int shadowQuality = renderer.getShadowQuality();
    if (ImGui::Combo("Shadows", &shadowQuality, "Off\0Low\0High\0")) renderer.setShadowQuality(shadowQuality);
    if (ImGui::Checkbox("VSync", &vsync)) glfwSwapInterval(vsync ? 1 : 0);
    if (saveFailed.load()) ImGui::TextUnformatted("Save failed. Retrying pending changes.");
    ImGui::Text("current block: %s", Controller::getCurBlock().c_str());
    ImGui::Text("player position: (%.1f, %.1f, %.1f)", playerPos.x, playerPos.y, playerPos.z);

	// 可是太阳啊
    ImGui::SliderFloat(" Sun Angle", &World::RunningWorld->sunAngle(), 0.0f, 360.0f);

	// 移速
    ImGui::SliderFloat(" Move Speed", &Player::GetInstance().getInfo().move_speed, 0.001f, 1.0f);

	// 重力
    ImGui::SliderFloat(" Gravity", &Player::GetInstance().getInfo().gravity, 0.001f, 0.01f);

	// 跳跃
    ImGui::SliderFloat(" jump", &Player::GetInstance().getInfo().jump, -1.0f, -0.1f);

	// 物理
	ImGui::Checkbox(" Physical", &Player::GetInstance().getInfo().physical);

	// 多连跳
	ImGui::Checkbox(" Multiple Jump", &Player::GetInstance().getInfo().multipleJump);
    ImGui::End();

    // 渲染
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}
