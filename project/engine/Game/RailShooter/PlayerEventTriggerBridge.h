#pragma once

namespace ReepEngine { class LevelEventRuntime; }
class Player;

class PlayerEventTriggerBridge {
public:
    PlayerEventTriggerBridge();
    ~PlayerEventTriggerBridge();

    void Initialize(Player* player, ReepEngine::LevelEventRuntime* eventRuntime);
    void Finalize();
    void Update(bool sweepPlayerTravel = false);
    void DrawImGui();

private:
    Player* player_ = nullptr;
    ReepEngine::LevelEventRuntime* eventRuntime_ = nullptr;
    bool enabled_ = true;
};
