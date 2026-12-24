#pragma once

#include "jp_telemetry.h"
#include "replay_clock.h"

#include <windows.h>

#include <map>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

enum class HudPhase {
    Running, Recording, Frozen, Stepping, SaveArmed, Saving, LoadArmed, Loading, Rewinding, Retaking,
    NeedGameplay, NeedCheckpoint, NeedRestore, FrameLimit, ReplayPreview, RetailPlayback
};

struct HudFrameInput {
    LONG frame;
    std::wstring held, pressed, mouse, events;
    bool operator==(const HudFrameInput&) const = default;
};

struct HudCheckpointSlot {
    unsigned selected;
    std::optional<bool> hasFile;
    std::optional<unsigned> armed;
    std::optional<LONG> frame;
    bool operator==(const HudCheckpointSlot&) const = default;
};

inline constexpr unsigned checkpointSlotCount = 10;
using CheckpointFrames = std::array<std::optional<LONG>, checkpointSlotCount>;

struct ControlHudState {
    HudPhase phase;
    LONG frame;
    int mouseX, mouseY;
    bool queuedMouse, mouseToggle, rewind;
    std::optional<HudFrameInput> lastInput;
    std::optional<LONG> seekFrame;
    bool continuousHotkey, cursorLockHotkey;
    HudCheckpointSlot checkpointSlot;
    std::optional<ReplayTime> replayTime{};
    bool freeCursor{}, previewMotion{};
    float liveX{},liveY{};
    bool operator==(const ControlHudState&) const = default;
};

struct TelemetryHudState {
    HudPhase phase;
    LONG frame;
    jp::GameplayTelemetry player;
    std::uint32_t ammoSpent;
    jp::ShotTiming shotTiming;
    std::optional<jp::PickupCycle> pickupCycle;
    jp::CutsceneSkip cutsceneSkip;
    jp::MemoryTelemetry memory;
    std::wstring scriptCommands;
    bool scriptCommandsEnabled;
    LONG freeMB{}, totalMB{};
    bool operator==(const TelemetryHudState&) const = default;
};

struct TasWindowLayout {
    std::optional<RECT> controls, timeline, telemetry;
    bool compact = false;
};

class TasWindowPlacement {
public:
    TasWindowLayout Update(HWND game, const ControlHudState& state, bool showTimeline);

private:
    RECT gameBounds_{};
    ULONGLONG refreshAt_ = 0;
    int fullHeight_ = 0, compactHeight_ = 0;
    bool showTimeline_ = false;
    TasWindowLayout layout_;
};

class ControlHud {
public:
    ControlHud();
    ~ControlHud();
    ControlHud(const ControlHud&) = delete;
    ControlHud& operator=(const ControlHud&) = delete;
    void Update(const ControlHudState& state, const std::optional<RECT>& bounds, bool compact, bool foreground);

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    HWND window_ = nullptr;
    ControlHudState state_{};
    RECT bounds_{};
    bool visible_ = false, compact_ = false, topmost_ = false;
};

class TelemetryHud {
public:
    TelemetryHud();
    ~TelemetryHud();
    TelemetryHud(const TelemetryHud&) = delete;
    TelemetryHud& operator=(const TelemetryHud&) = delete;
    void Update(const TelemetryHudState& state, const std::optional<RECT>& bounds, bool foreground);
    bool Visible() const { return visible_; }

private:
    static LRESULT CALLBACK WindowProc(HWND, UINT, WPARAM, LPARAM);
    HWND window_ = nullptr;
    TelemetryHudState state_{};
    RECT bounds_{};
    bool visible_ = false, topmost_ = false;
};

using CheckpointNames = std::map<LONG, std::wstring>;
constexpr int checkpointNameLimit = 48;

struct TimelineWindowState {
    LONG current, length, selected;
    std::vector<LONG> checkpoints;
    std::optional<LONG> seek;
    std::optional<HudFrameInput> input;
    bool seekingEnabled, loadArmed, recording, needsRestore, retaking;
    bool canSetStart, canAddCheckpoint, canRecord, canReview, reviewing, canExport, hasAlternate, canUndo;
    CheckpointNames names{};
    bool operator==(const TimelineWindowState&) const = default;
};

enum class TimelineAction { Seek, MarkFrame, Checkpoint, Record, Review, Stop, Export, Undo, Rename };

struct TimelineRequest {
    TimelineAction action;
    LONG frame;
    std::optional<unsigned> slot;
    bool alternate = false;
    std::wstring name{};
};

class TimelineWindow {
public:
    explicit TimelineWindow(HWND game, HWND volatile* namePanel = nullptr);
    bool Editing() const { return editor_ != nullptr; }
    ~TimelineWindow();
    TimelineWindow(const TimelineWindow&) = delete;
    TimelineWindow& operator=(const TimelineWindow&) = delete;

    bool Available() const { return window_ != nullptr; }
    void Pump();
    void Update(TimelineWindowState state, const std::optional<RECT>& bounds, bool foreground);
    LONG SelectedFrame(LONG current, LONG length) const;
    bool ViewedAlternate(bool hasAlternate) const { return hasAlternate && alternate_.value_or(true); }
    void FollowCurrent(std::optional<bool> alternate = std::nullopt);
    void Notice(std::wstring message);
    std::optional<TimelineRequest> TakeRequest();

private:
    static LRESULT CALLBACK WindowProc(HWND, UINT, WPARAM, LPARAM);
    void Click(POINT point);
    void BeginRename(LONG frame);
    void EndRename(bool commit);
    HWND volatile* namePanel_;
    HWND editor_ = nullptr;
    LONG editingFrame_ = 0;
    bool editingAlternate_ = false;
    void RegisterShortcuts(bool registerKeys);

    HWND game_, window_ = nullptr;
    TimelineWindowState state_{};
    std::optional<LONG> selection_;
    std::optional<TimelineRequest> request_;
    std::wstring notice_;
    RECT bounds_{};
    bool visible_ = false, topmost_ = false;
    bool shortcuts_ = false;
    std::optional<bool> alternate_;
    std::size_t checkpointPage_ = 0;
};


class TrafficHud {
public:
    TrafficHud();
    ~TrafficHud();
    void Update(std::vector<std::wstring> lines, bool visible);
private:
    static LRESULT CALLBACK WindowProc(HWND, UINT, WPARAM, LPARAM);
    HWND window_=nullptr;
    std::vector<std::wstring> lines_;
    RECT bounds_{};
    bool visible_=false, topmost_=false;
};
