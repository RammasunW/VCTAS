#include "control_hud.h"
#include "shortcuts.h"
#include "ui_language.h"
#include <windowsx.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <cstdio>
#include <iterator>
#include <string_view>
#include <utility>

namespace {
// Publish the complete panel in one blit so capture never sees the background pass.
struct PanelBuffer {
    HDC dc{};
    HBITMAP bitmap{};
    LONG width{}, height{};
    ~PanelBuffer() {
        if (dc) DeleteDC(dc);
        if (bitmap) DeleteObject(bitmap);
    }
    bool prepare(HDC target, LONG w, LONG h) {
        if (!dc) dc = CreateCompatibleDC(target);
        if (!dc) return false;
        if (bitmap && width == w && height == h) return true;
        auto next = CreateCompatibleBitmap(target, w, h);
        if (!next) return false;
        if (!SelectObject(dc, next)) {
            DeleteObject(next);
            return false;
        }
        if (bitmap) DeleteObject(bitmap);
        bitmap = next;
        width = w;
        height = h;
        return true;
    }
};

template<class Draw>
void PaintPanel(HWND window, HDC target, Draw draw) {
    static thread_local PanelBuffer buffer;
    RECT rect{};
    if (!GetClientRect(window, &rect) || IsRectEmpty(&rect)) return;
    if (buffer.prepare(target, rect.right, rect.bottom)) {
        const int saved = SaveDC(buffer.dc);
        if (saved) {
            draw(buffer.dc);
            RestoreDC(buffer.dc, saved);
            if (BitBlt(target, 0, 0, rect.right, rect.bottom, buffer.dc, 0, 0, SRCCOPY)) return;
        }
    }
    draw(target);
}

constexpr wchar_t windowClass[] = L"VcTasControlHud";
constexpr wchar_t telemetryClass[] = L"VcTasTelemetry";
constexpr int panelWidth = 312, compactHeight = 132, guideHeight = 302, mouseGuideHeight = 347;
constexpr LONG timelineWidth = 640, timelineHeight = 330;
constexpr LONG desktopMargin = 12;
constexpr int inputHeight = 100;
constexpr int checkpointSlotHeight = 44;
constexpr LONG telemetryHeight = 626;
static_assert(jp::DisplayScriptOffset(0x3781Eu) == 1846);
constexpr COLORREF background = RGB(17, 23, 31), surface = RGB(28, 38, 50), border = RGB(61, 79, 99),
                   text = RGB(239, 246, 252), muted = RGB(169, 188, 205), accent = RGB(114, 232, 207),
                   highlight = RGB(255, 205, 127);

const wchar_t* PhaseText(HudPhase phase) {
    switch (phase) {
    case HudPhase::Running: return ui::Text(L"Running", L"运行中");
    case HudPhase::Recording: return ui::Text(L"Recording 30 FPS", L"录制中（30 FPS）");
    case HudPhase::Frozen: return ui::Text(L"Frozen", L"已冻结");
    case HudPhase::Stepping: return ui::Text(L"Stepping", L"单帧推进中");
    case HudPhase::SaveArmed: return ui::Text(L"Press F5 to save", L"按 F5 保存");
    case HudPhase::Saving: return ui::Text(L"Saving checkpoint", L"正在保存检查点");
    case HudPhase::LoadArmed: return ui::Text(L"Press F9 to load", L"按 F9 读取");
    case HudPhase::Loading: return ui::Text(L"Loading checkpoint", L"正在读取检查点");
    case HudPhase::Rewinding: return ui::Text(L"Rewinding", L"正在回退");
    case HudPhase::Retaking: return ui::Text(L"Replaying retake", L"正在回放续录前缀");
    case HudPhase::NeedGameplay: return ui::Text(L"Resume gameplay", L"请返回游戏");
    case HudPhase::NeedCheckpoint: return ui::Text(L"Save to start", L"保存起点后开始");
    case HudPhase::NeedRestore: return ui::Text(L"Restore to resume", L"恢复后继续");
    case HudPhase::FrameLimit: return ui::Text(L"Frame limit", L"已达帧数上限");
    case HudPhase::ReplayPreview: return ui::Text(L"Retail replay preview", L"游戏内置回放预览");
    case HudPhase::RetailPlayback: return ui::Text(L"In-game replay", L"游戏内置回放");
    }
    return L"";
}

int PanelHeight(const ControlHudState& state, bool compact) {
    const int controls = compact ? compactHeight :
        (state.queuedMouse ? mouseGuideHeight : guideHeight) + (state.continuousHotkey ? 21 : 0) +
        (state.cursorLockHotkey ? 21 : 0);
    return controls + checkpointSlotHeight + (state.lastInput ? inputHeight : 0);
}

constexpr TasWindowLayout ArrangeTools(RECT area, RECT game, LONG height, bool timeline, bool compact) {
    area.left += desktopMargin;
    area.top += desktopMargin;
    area.right -= desktopMargin;
    area.bottom -= desktopMargin;
    const LONG spaceWidth = area.right - area.left;
    const bool sideBySide = timeline && spaceWidth >= timelineWidth + desktopMargin + panelWidth;
    const LONG width = sideBySide ? timelineWidth + desktopMargin + panelWidth : timeline ? timelineWidth : panelWidth;
    const LONG totalHeight = sideBySide ? (std::max)(height, timelineHeight) :
        timeline ? timelineHeight + desktopMargin + height : height;
    if (spaceWidth < width || area.bottom - area.top < totalHeight)
        return {};
    const LONG x = std::clamp(game.left, area.left, area.right - width);
    const LONG y = std::clamp(game.top, area.top, area.bottom - totalHeight);
    const LONG controlsX = sideBySide ? x + timelineWidth + desktopMargin : x;
    const LONG controlsY = timeline && !sideBySide ? y + timelineHeight + desktopMargin : y;
    TasWindowLayout result{RECT{controlsX, controlsY, controlsX + panelWidth, controlsY + height}, {}, {}, compact};
    if (timeline)
        result.timeline = RECT{x, y, x + timelineWidth, y + timelineHeight};
    return result;
}

constexpr std::array<RECT, 4> AreasOutsideGame(RECT work, RECT game) {
    // Each strip lies wholly outside the game. The margins also cover its window border.
    return {{{(std::max)(work.left, game.right), work.top, work.right, work.bottom},
             {work.left, work.top, (std::min)(work.right, game.left), work.bottom},
             {work.left, (std::max)(work.top, game.bottom), work.right, work.bottom},
             {work.left, work.top, work.right, (std::min)(work.bottom, game.top)}}};
}

struct DesktopSearch {
    RECT game;
    HMONITOR gameMonitor;
    LONG fullHeight, compactHeight;
    bool showTimeline;
    TasWindowLayout layout{};
    int rank = 4;
    std::int64_t distance = 0;
};

BOOL CALLBACK FindDesktopSpace(HMONITOR monitor, HDC, LPRECT, LPARAM data) {
    auto& search = *reinterpret_cast<DesktopSearch*>(data);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info))
        return TRUE;
    for (const auto& area : AreasOutsideGame(info.rcWork, search.game)) {
        auto layout = ArrangeTools(area, search.game, search.fullHeight, search.showTimeline, false);
        if (!layout.controls)
            layout = ArrangeTools(area, search.game, search.compactHeight, search.showTimeline, true);
        if (!layout.controls)
            continue;
        const int rank = (monitor == search.gameMonitor ? 2 : 0) + layout.compact;
        const auto& nearest = layout.timeline.value_or(*layout.controls);
        const std::int64_t dx = (std::max)({0L, nearest.left - search.game.right, search.game.left - nearest.right});
        const std::int64_t dy = (std::max)({0L, nearest.top - search.game.bottom, search.game.top - nearest.bottom});
        const auto distance = dx * dx + dy * dy;
        if (rank < search.rank || (rank == search.rank && distance < search.distance)) {
            search.layout = layout;
            search.rank = rank;
            search.distance = distance;
        }
    }
    return TRUE;
}

struct TelemetryPlacement {
    RECT game;
    const TasWindowLayout& tools;
    std::optional<RECT> bounds;
    std::int64_t distance = INT64_MAX;
};

void PlaceTelemetryIn(RECT area, TelemetryPlacement& placement, unsigned toolIndex = 0) {
    if (area.right - area.left < panelWidth + 2 * desktopMargin ||
        area.bottom - area.top < telemetryHeight + 2 * desktopMargin)
        return;
    const auto tool = toolIndex == 0 ? placement.tools.controls : placement.tools.timeline;
    RECT intersection{};
    if (toolIndex < 2) {
        if (tool && IntersectRect(&intersection, &area, &*tool)) {
            for (const auto& free : AreasOutsideGame(area, *tool))
                PlaceTelemetryIn(free, placement, toolIndex + 1);
        } else {
            PlaceTelemetryIn(area, placement, toolIndex + 1);
        }
        return;
    }
    const auto x = std::clamp(placement.game.left, area.left + desktopMargin,
                              area.right - panelWidth - desktopMargin);
    const auto y = std::clamp(placement.game.top, area.top + desktopMargin,
                              area.bottom - telemetryHeight - desktopMargin);
    const RECT bounds{x, y, x + panelWidth, y + telemetryHeight};
    const std::int64_t dx = (std::max)({0L, bounds.left - placement.game.right, placement.game.left - bounds.right});
    const std::int64_t dy = (std::max)({0L, bounds.top - placement.game.bottom, placement.game.top - bounds.bottom});
    if (dx * dx + dy * dy < placement.distance) {
        placement.bounds = bounds;
        placement.distance = dx * dx + dy * dy;
    }
}

BOOL CALLBACK FindTelemetrySpace(HMONITOR monitor, HDC, LPRECT, LPARAM data) {
    auto& placement = *reinterpret_cast<TelemetryPlacement*>(data);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, &info))
        for (const auto& area : AreasOutsideGame(info.rcWork, placement.game))
            PlaceTelemetryIn(area, placement);
    return TRUE;
}

constexpr wchar_t panelPositionFile[] = L"\\ViceCityTAS-panel-positions.ini";

std::wstring PanelPositionPath() {
    wchar_t directory[MAX_PATH]{};
    const auto length = GetEnvironmentVariableW(L"LOCALAPPDATA", directory, MAX_PATH);
    return length && length < MAX_PATH ? std::wstring(directory) + panelPositionFile : L"";
}

std::optional<RECT> SavedPanelBounds(const std::optional<RECT>& bounds, const wchar_t* panel) {
    if (!bounds)
        return {};
    const auto path = PanelPositionPath();
    wchar_t value[96]{};
    POINT point{};
    if (path.empty() || !GetPrivateProfileStringW(panel, L"Position", L"", value, 96, path.c_str()) ||
        swscanf_s(value, L"%ld %ld", &point.x, &point.y) != 2 || !MonitorFromPoint(point, MONITOR_DEFAULTTONULL))
        return bounds;
    auto placed = *bounds;
    OffsetRect(&placed, point.x - placed.left, point.y - placed.top);
    return placed;
}

bool HandlePanelDrag(HWND window, UINT message, LPARAM position, const wchar_t* panel) {
    if (message == WM_LBUTTONDOWN)
        SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    // The header is the drag handle. Keep the game focused while moving it.
    static HWND dragging = nullptr;
    static POINT grab{}, origin{};
    if (message == WM_LBUTTONDOWN && HIWORD(position) < 32) {
        RECT rect{};
        GetWindowRect(window, &rect);
        origin = {rect.left, rect.top};
        GetCursorPos(&grab);
        dragging = window;
        SetCapture(window);
        return true;
    }
    if (message == WM_RBUTTONUP && HIWORD(position) < 32) {
        const auto path = PanelPositionPath();
        if (!path.empty())
            WritePrivateProfileStringW(panel, L"Position", nullptr, path.c_str());
        return true;
    }
    if (dragging != window)
        return false;
    if (message == WM_MOUSEMOVE) {
        POINT cursor{};
        GetCursorPos(&cursor);
        SetWindowPos(window, nullptr, origin.x + cursor.x - grab.x, origin.y + cursor.y - grab.y,
                     0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOZORDER);
        return true;
    }
    if (message == WM_LBUTTONUP || message == WM_CAPTURECHANGED) {
        dragging = nullptr;
        RECT rect{};
        GetWindowRect(window, &rect);
        const auto path = PanelPositionPath();
        const auto value = std::to_wstring(rect.left) + L" " + std::to_wstring(rect.top);
        if (!path.empty())
            WritePrivateProfileStringW(panel, L"Position", value.c_str(), path.c_str());
        if (GetCapture() == window)
            ReleaseCapture();
        return true;
    }
    return false;
}

void PositionTool(HWND window, const std::optional<RECT>& next, bool /*foreground*/,
                  RECT& bounds, bool& visible, bool& topmost) {
    if (!next) {
        if (visible)
            ShowWindow(window, SW_HIDE);
        visible = false;
        return;
    }
    RECT current{};
    GetWindowRect(window, &current);
    if (!visible || !topmost || !EqualRect(&*next, &current)) {
        visible = SetWindowPos(window, HWND_TOPMOST, next->left, next->top,
                               next->right - next->left, next->bottom - next->top,
                               SWP_NOACTIVATE | SWP_SHOWWINDOW | (topmost ? SWP_NOZORDER : 0)) != FALSE;
        bounds = *next;
        topmost = true;
    }
}

const wchar_t* MovementText(jp::MovementControl state) {
    switch (state) {
    case jp::MovementControl::Ready: return ui::Text(L"Movement ready", L"角色可操作");
    case jp::MovementControl::Locked: return ui::Text(L"Movement locked \u00b7 game controls disabled", L"角色无法操作 · 游戏输入已锁定");
    case jp::MovementControl::Cutscene: return ui::Text(L"Movement locked \u00b7 cutscene", L"角色无法操作 · 过场动画");
    case jp::MovementControl::Limited: return ui::Text(L"Movement limited \u00b7 player state", L"角色操作受当前状态限制");
    default: return ui::Text(L"Movement unavailable", L"角色暂不可操作");
    }
}

const wchar_t* CutsceneText(jp::CutsceneSkip status, bool running) {
    switch (status) {
    case jp::CutsceneSkip::Loading: return ui::Text(L"Cutscene loading", L"正在加载过场动画");
    case jp::CutsceneSkip::Waiting: return ui::Text(L"Cutscene \u00b7 skip unavailable", L"过场动画 · 暂不可跳过");
    case jp::CutsceneSkip::Ready: return running ? ui::Text(L"Cutscene skippable \u00b7 Enter", L"过场可跳过 · 按 Enter") : ui::Text(L"Skip next step \u00b7 Enter + PgDn", L"下一帧可跳过 · Enter + PgDn");
    case jp::CutsceneSkip::Accepted: return ui::Text(L"Cutscene skip accepted", L"已跳过过场动画");
    default: return L"";
    }
}

void Fill(HDC dc, RECT rect, COLORREF color) {
    SetDCBrushColor(dc, color);
    FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void Label(HDC dc, RECT rect, const wchar_t* label, COLORREF color, UINT alignment = DT_LEFT) {
    SetTextColor(dc, color);
    DrawTextW(dc, label, -1, &rect, alignment | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
}

void DrawFrameInput(HDC dc, const HudFrameInput& input) {
    Fill(dc, {14, 113, 298, 207}, surface);
    const auto title = ui::Text(L"Frame ", L"帧 ") + std::to_wstring(input.frame) + ui::Text(L" input", L" 输入");
    Label(dc, {22, 117, 290, 135}, title.c_str(), accent);
    const auto held = ui::Text(L"Held: ", L"按住：") + (input.held.empty() ? std::wstring(ui::Text(L"None", L"无")) : input.held);
    const auto pressed = ui::Text(L"Pressed: ", L"新按下：") + (input.pressed.empty() ? std::wstring(ui::Text(L"None", L"无")) : input.pressed);
    Label(dc, {22, 134, 290, 152}, held.c_str(), text);
    Label(dc, {22, 152, 290, 170}, pressed.c_str(), muted);
    Label(dc, {22, 170, 290, 188}, (ui::Text(L"Mouse: ", L"鼠标：") + input.mouse).c_str(), text);
    if (!input.events.empty())
        Label(dc, {22, 188, 290, 205}, (ui::Text(L"Key events: ", L"按键事件：") + input.events).c_str(), muted);
}

const wchar_t* VehicleText(const jp::GameplayTelemetry& player) {
    switch (player.vehicleState) {
    case jp::VehicleState::Inside: return ui::Text(L"In vehicle", L"在载具内");
    case jp::VehicleState::Entering: return player.inVehicle ? ui::Text(L"Entering \u00b7 inside", L"正在上车 · 已在车内") : ui::Text(L"Entering vehicle", L"正在上车");
    case jp::VehicleState::Exiting: return player.inVehicle ? ui::Text(L"Exiting \u00b7 inside", L"正在下车 · 仍在车内") : ui::Text(L"Exiting \u00b7 clear", L"正在下车 · 已离开载具");
    default: return ui::Text(L"On foot", L"步行");
    }
}

void DrawTelemetry(HDC dc, const jp::GameplayTelemetry& player, std::uint32_t ammoSpent, jp::ShotTiming shot,
                   std::optional<jp::PickupCycle> pickupCycle) {
    Fill(dc, {14, 113, 298, 221}, surface);
    wchar_t pose[48], speed[48], velocity[70]{}, equipped[70];
    swprintf_s(speed, L"%ls", ui::Text(L"Speed unavailable", L"速度不可用"));
    swprintf_s(equipped, L"%ls", ui::Text(L"Weapon unavailable", L"武器不可用"));
    swprintf_s(pose, L"%ls", VehicleText(player));
    if (player.vehicleModel)
        swprintf_s(pose, L"%ls #%u", VehicleText(player), static_cast<unsigned>(player.vehicleModel));
    if (player.velocityValid) {
        const auto& v = player.velocity;
        swprintf_s(speed, L"XY %.3g u/s", std::hypot(static_cast<double>(v[0]), static_cast<double>(v[1])));
        swprintf_s(velocity, L"VX %+.4g   VY %+.4g   VZ %+.4g", v[0], v[1], v[2]);
    }
    Label(dc, {22, 117, 186, 135}, pose, text);
    Label(dc, {187, 117, 290, 135}, speed, accent, DT_RIGHT);
    Label(dc, {22, 134, 290, 153}, velocity, muted);

    static const wchar_t* const names[]{ui::Text(L"Unarmed", L"空手"), ui::Text(L"Brass knuckles", L"指虎"), ui::Text(L"Screwdriver", L"螺丝刀"), ui::Text(L"Golf club", L"高尔夫球杆"), ui::Text(L"Nightstick", L"警棍"),
        ui::Text(L"Knife", L"刀"), ui::Text(L"Baseball bat", L"棒球棍"), ui::Text(L"Hammer", L"锤子"), ui::Text(L"Cleaver", L"切肉刀"), ui::Text(L"Machete", L"砍刀"), ui::Text(L"Katana", L"武士刀"), ui::Text(L"Chainsaw", L"电锯"), ui::Text(L"Grenade", L"手雷"),
        ui::Text(L"Remote grenade", L"遥控手雷"), ui::Text(L"Tear gas", L"催泪瓦斯"), ui::Text(L"Molotov", L"燃烧瓶"), ui::Text(L"Rocket", L"火箭弹"), ui::Text(L"Pistol", L"手枪"), ui::Text(L"Python", L"蟒蛇左轮"), ui::Text(L"Shotgun", L"霰弹枪"), L"SPAS-12",
        ui::Text(L"Stubby shotgun", L"短管霰弹枪"), L"Tec-9", L"Uzi", ui::Text(L"Silenced Ingram", L"消音英格拉姆"), L"MP5", L"M4", ui::Text(L"Ruger", L"鲁格步枪"), ui::Text(L"Sniper rifle", L"狙击步枪"),
        ui::Text(L"Laser sniper", L"激光瞄准狙击枪"), ui::Text(L"Rocket launcher", L"火箭发射器"), ui::Text(L"Flamethrower", L"火焰喷射器"), L"M60", ui::Text(L"Minigun", L"加特林机枪"), ui::Text(L"Detonator", L"引爆器"), ui::Text(L"Heli cannon", L"直升机机炮"), ui::Text(L"Camera", L"相机")};
    const auto& weapon = player.weapon;
    if (weapon.state != jp::WeaponState::Unknown && weapon.type < std::size(names)) {
        if (weapon.type < 12 || weapon.type == 34)
            swprintf_s(equipped, L"%ls", names[weapon.type]);
        else
            swprintf_s(equipped, ui::Text(L"%ls   %u / %u ammo", L"%ls   弹药 %u / %u"), names[weapon.type], weapon.loaded, weapon.total);
    }
    Label(dc, {22, 158, 290, 177}, equipped, text);
    if (pickupCycle) {
        wchar_t pickups[48];
        swprintf_s(pickups, ui::Text(L"Pickups %u/6  \u00b7  next %u/6", L"拾取检测 %u/6  ·  下一帧 %u/6"), pickupCycle->current, pickupCycle->next);
        Label(dc, {22, 197, 290, 217}, pickups, muted);
    }
    if (weapon.type < 12 || weapon.type == 34)
        return;
    wchar_t timing[48]{};
    if (weapon.state == jp::WeaponState::Reloading)
        swprintf_s(timing, ui::Text(L"Reload timer  %u ms", L"换弹计时 %u 毫秒"), weapon.reloadMs);
    else if (weapon.state == jp::WeaponState::OutOfAmmo)
        swprintf_s(timing, ui::Text(L"Out of ammo", L"弹药耗尽"));
    else if (shot.nextFrames)
        swprintf_s(timing, ui::Text(L"Next ~%u %ls if held", L"持续射击约 %u %ls后开火"), shot.nextFrames, shot.nextFrames == 1 ? ui::Text(L"frame", L"帧") : ui::Text(L"frames", L"帧"));
    else if (shot.tracking)
        swprintf_s(timing, ui::Text(L"Measuring shot interval", L"正在测量射击间隔"));
    Label(dc, {22, 176, 187, 195}, timing, muted);
    if (ammoSpent) {
        wchar_t spent[32];
        swprintf_s(spent, ui::Text(L"Ammo \u2212%u", L"弹药 −%u"), ammoSpent);
        Label(dc, {184, 176, 290, 195}, spent, highlight, DT_RIGHT);
    }
}

std::wstring DisplayName(std::string_view name) {
    return {name.begin(), name.end()};
}

int DrawMemory(HDC dc, const jp::MemoryTelemetry& memory, int top) {
    if (!memory.available) {
        Label(dc, {22, top, 291, top + 26}, ui::Text(L"Waiting for live gameplay", L"等待进入正常游戏画面"), muted);
        return top + 26;
    }
    int y = top;
    constexpr int rowHeight = 20;
    const auto row = [&](const wchar_t* caption, const std::wstring& value, COLORREF color = text) {
        Fill(dc, {14, y, 298, y + rowHeight}, (y - top) / rowHeight % 2 ? background : surface);
        Label(dc, {22, y, 101, y + rowHeight}, caption, muted);
        Label(dc, {104, y, 291, y + rowHeight}, value.c_str(), color);
        y += rowHeight;
    };
    row(ui::Text(L"On mission", L"任务标志"), memory.missionFlagValid ? std::to_wstring(memory.missionFlag) : L"—");
    const auto& marker = memory.marker;
    std::wstring markerText = L"—";
    if (marker.script[0]) {
        markerText = DisplayName(marker.script.data()) + L" · ";
        if (marker.frames == 1 && !marker.estimate)
            markerText += ui::Text(L"Next frame", L"下一帧");
        else if (marker.frames)
            markerText += L"~" + std::to_wstring(marker.frames) +
                (marker.frames == 1 ? ui::Text(L" frame", L" 帧") : ui::Text(L" frames", L" 帧"));
        else
            markerText += ui::Text(L"Waiting on script clock", L"等待脚本计时");
    }
    row(ui::Text(L"Marker check", L"任务点检查"), markerText, marker.frames == 1 ? accent : text);
    const auto& phone = memory.phone;
    const wchar_t* status = L"—";
    switch (phone.state) {
    case jp::PhoneState::Locked: status = ui::Text(L"Story gate locked", L"剧情条件未满足"); break;
    case jp::PhoneState::WaitingToArm: status = ui::Text(L"Timer waiting to start", L"等待开始计时"); break;
    case jp::PhoneState::Active: status = ui::Text(L"Call in progress", L"通话流程进行中"); break;
    case jp::PhoneState::Delayed: status = ui::Text(L"Cooldown", L"冷却中"); break;
    case jp::PhoneState::Blocked: status = ui::Text(L"Cooldown done · blocked", L"冷却结束 · 条件未满足"); break;
    case jp::PhoneState::Eligible: status = ui::Text(L"Cooldown done · waiting", L"冷却结束 · 等待触发"); break;
    default: break;
    }
    auto phoneText = std::wstring(status);
    if (phone.state == jp::PhoneState::Delayed)
        phoneText += phone.remainingFrames ? L" · ~" + std::to_wstring(phone.remainingFrames) + ui::Text(L"f", L" 帧") : L" · —";
    row(ui::Text(L"Phone", L"来电"), phoneText);
    for (unsigned i = 0; i < memory.dialogue.size(); ++i) {
        const auto& voice = memory.dialogue[i];
        auto value = voice.name[0] ? DisplayName(voice.name.data()) : std::wstring{};
        if (!value.empty())
            value += L" · ";
        switch (voice.state) {
        case jp::DialogueState::Loading: value += ui::Text(L"Loading / queued", L"加载 / 等待中"); break;
        case jp::DialogueState::Playing:
            if (voice.timed) {
                if (voice.estimate)
                    value += L"~";
                value += std::to_wstring(voice.remainingFrames) + ui::Text(L"f left", L" 帧后结束");
            } else {
                value += ui::Text(L"Playing", L"播放中");
            }
            break;
        case jp::DialogueState::Finished: value += ui::Text(L"Finished", L"已结束"); break;
        default: value += L"—"; break;
        }
        const auto label = ui::Text(L"Dialogue ", L"对白 ") + std::to_wstring(i + 1);
        row(label.c_str(), value);
    }
    for (unsigned i = 0; i < memory.vehicles.size(); ++i) {
        const auto& vehicle = memory.vehicles[i];
        wchar_t value[64]{};
        if (vehicle.live) {
            const auto name = vehicle.name[0] ? DisplayName(vehicle.name.data()) : std::to_wstring(vehicle.model);
            const auto seconds = (static_cast<std::uint64_t>(vehicle.registeredMs) + 500) / 1000;
            swprintf_s(value, L"%.12ls · %us", name.c_str(), static_cast<unsigned>(seconds));
        } else if (vehicle.pointer) {
            swprintf_s(value, L"0x%08X", vehicle.pointer);
        }
        const auto label = ui::Text(L"Kept car ", L"保留车辆 ") + std::to_wstring(i + 1);
        row(label.c_str(), value[0] ? value : ui::Text(L"Empty", L"空"));
    }
    for (unsigned i = 0; i < memory.scriptCount; ++i) {
        const auto& script = memory.scripts[i];
        row(ui::Text(L"Script", L"任务脚本"), DisplayName(script.name.data()), accent);
        const bool missionOffset = script.instruction >= jp::missionScriptBase;
        const auto offset = jp::DisplayScriptOffset(script.instruction);
        wchar_t value[64];
        if (script.waitMs)
            swprintf_s(value, ui::Text(L"%u · %04X · ~%uf", L"%u · %04X · 约 %u 帧"), offset,
                       static_cast<unsigned>(script.opcode), jp::FramesForGameMilliseconds(script.waitMs));
        else
            swprintf_s(value, L"%u · %04X", offset, static_cast<unsigned>(script.opcode));
        row(missionOffset ? ui::Text(L"Local offset", L"局部偏移") : ui::Text(L"Script IP", L"脚本指针"), value);
    }
    if (!memory.scriptCount)
        row(ui::Text(L"Script", L"任务脚本"), L"—");
    return y;
}

void DrawPanel(HDC dc, const ControlHudState& state, bool compact) {
    const int height = PanelHeight(state, compact);
    Fill(dc, {0, 0, panelWidth, height}, border);
    Fill(dc, {1, 1, panelWidth - 1, height - 1}, background);
    Fill(dc, {14, 44, 151, 105}, surface);
    Fill(dc, {161, 44, 298, 105}, surface);
    SetBkMode(dc, TRANSPARENT);
    HFONT regular = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                                ui::Text(L"Segoe UI", L"Microsoft YaHei UI"));
    HFONT bold = CreateFontW(-15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                             ui::Text(L"Segoe UI", L"Microsoft YaHei UI"));
    HGDIOBJ prior = SelectObject(dc, bold ? bold : GetStockObject(DEFAULT_GUI_FONT));
    Label(dc, {14, 8, 151, 36}, ui::Text(L"Vice City TAS", L"《罪恶都市》TAS"), text);
    const auto* phase = state.replayTime && state.phase == HudPhase::Retaking ? ui::Text(L"Replaying", L"正在回放") : PhaseText(state.phase);
    wchar_t seek[32];
    if (state.seekFrame) {
        swprintf_s(seek, state.phase == HudPhase::LoadArmed ? ui::Text(L"F9 to seek %ld", L"按 F9 跳到第 %ld 帧") : ui::Text(L"Seeking %ld", L"正在跳到第 %ld 帧"), *state.seekFrame);
        phase = seek;
    }
    Label(dc, {155, 8, 298, 36}, phase, accent, DT_RIGHT);

    wchar_t frame[32];
    if (state.frame >= 0)
        swprintf_s(frame, ui::Text(L"Frame %ld", L"帧 %ld"), state.frame);
    else
        swprintf_s(frame, L"%ls", ui::Text(L"Frame \u2014", L"帧 —"));
    Label(dc, {23, 49, 145, 72}, frame, text);
    if (state.replayTime) {
        const auto& timer = *state.replayTime;
        Label(dc, {170, 49, 294, 72}, ui::Text(L"Real time", L"实际用时"), accent);
        SelectObject(dc, regular ? regular : GetStockObject(DEFAULT_GUI_FONT));
        Label(dc, {23, 73, 145, 96}, ReplayTime::format(timer.idealMs()).c_str(), muted);
        Label(dc, {170, 73, 294, 96}, ReplayTime::format(timer.elapsedMs).c_str(), text);
        Fill(dc, {14, 109, 298, 149}, surface);
        Label(dc, {22, 110, 165, 148}, ui::Text(L"Drift vs 30 FPS", L"相对 30 帧的偏差"), muted);
        Label(dc, {165, 110, 290, 148}, timer.drift().c_str(),
              timer.driftMs() > 100 ? highlight : accent, DT_RIGHT);
    } else {
        Label(dc, {170, 49, 294, 72}, state.queuedMouse ? ui::Text(L"Queued mouse", L"鼠标位移预设") : state.freeCursor ? ui::Text(L"Free cursor", L"自由光标") : state.previewMotion ? ui::Text(L"Pending ~",L"预计位移") : ui::Text(L"Last mouse",L"上帧位移"),
              state.queuedMouse ? highlight : accent);
        SelectObject(dc, regular ? regular : GetStockObject(DEFAULT_GUI_FONT));
        wchar_t axes[36];
        if(state.queuedMouse) swprintf_s(axes, L"X %+d   Y %+d", state.mouseX, state.mouseY);
        else swprintf_s(axes, L"X %+.4g  Y %+.4g", double(state.liveX), double(state.liveY));
        if (state.frame >= 0)
            Label(dc, {23, 73, 145, 96}, ui::MovieTime(static_cast<unsigned>(state.frame)).c_str(), muted);
        Label(dc, {165, 73, 298, 96}, axes, muted);

        const auto& slot = state.checkpointSlot;
        Fill(dc, {14, 109, 298, 149}, surface);
        const auto name = ui::Text(L"Slot ", L"槽 ") + std::to_wstring(slot.selected) +
            (slot.selected == 1 ? ui::Text(L"  \u00B7  Movie start", L"  ·  录像起点") : ui::Text(L"  \u00B7  Retry point", L"  ·  重试点"));
        Label(dc, {22, 109, 207, 130}, name.c_str(), accent);
        const std::wstring fileStatus = !slot.hasFile ? ui::Text(L"Unknown", L"未知") : !*slot.hasFile ? ui::Text(L"Empty", L"空") :
            slot.frame ? ui::Text(L"Frame ", L"帧 ") + std::to_wstring(*slot.frame) : ui::Text(L"Occupied", L"已有存档");
        Label(dc, {188, 109, 290, 130}, fileStatus.c_str(), muted, DT_RIGHT);
        std::wstring slotHint = ui::Text(L"F6 Previous slot    F7 Next slot", L"F6 上一槽    F7 下一槽");
        COLORREF slotHintColor = muted;
        if (slot.armed && state.phase == HudPhase::SaveArmed) {
            slotHintColor = highlight;
            if (*slot.armed != slot.selected)
                slotHint = ui::Text(L"Select armed slot ", L"请先选回槽 ") + std::to_wstring(*slot.armed) + ui::Text(L" before F5", L"，再按 F5");
            else
                slotHint = (!slot.hasFile ? ui::Text(L"F5 may overwrite slot ", L"F5 可能覆盖槽 ") :
                             *slot.hasFile ? ui::Text(L"F5 overwrites slot ", L"F5 将覆盖槽 ") : ui::Text(L"F5 saves to slot ", L"F5 保存到槽 ")) +
                    std::to_wstring(slot.selected);
        } else if (slot.armed && state.phase == HudPhase::LoadArmed) {
            slotHintColor = highlight;
            slotHint = (*slot.armed == slot.selected ? ui::Text(L"F9 loads slot ", L"F9 读取槽 ") : ui::Text(L"Select armed slot ", L"请先选回槽 ")) +
                std::to_wstring(*slot.armed) + (*slot.armed == slot.selected ? L"" : ui::Text(L" before F9", L"，再按 F9"));
        }
        Label(dc, {22, 128, 290, 148}, slotHint.c_str(), slotHintColor);

    }
    POINT contents{};
    OffsetViewportOrgEx(dc, 0, checkpointSlotHeight, &contents);
    const int offset = state.lastInput ? inputHeight : 0;
    if (state.lastInput)
        DrawFrameInput(dc, *state.lastInput);
    if (compact) {
        const auto hint = state.phase == HudPhase::Recording ? ui::Text(L"Home/Insert Freeze   PgDn Step & freeze", L"Home/Insert 冻结    PgDn 单帧后冻结") :
            state.phase == HudPhase::Running ? ui::Text(L"Insert   Freeze for frame controls", L"Insert 冻结并使用帧控制") :
            state.continuousHotkey ? ui::Text(L"Home Record    PgDn Step    F10 Export", L"Home 录制    PgDn 单帧    F10 导出") : ui::Text(L"PgDn Step    F4/F5 Save    F11/F9 Back", L"PgDn 单帧    F4/F5 保存    F11/F9 回退");
        Label(dc, {14, 106 + offset, 298, 129 + offset}, hint, muted);
    } else {
        int row = 113 + offset;
        auto shortcut = [&](const wchar_t* keys, const wchar_t* meaning) {
            RECT line{14, row, 298, row + 21};
            if ((row - 113 - offset) / 21 % 2 == 0)
                Fill(dc, line, surface);
            Label(dc, {22, row, 127, row + 21}, keys, text);
            Label(dc, {130, row, 293, row + 21}, meaning, muted);
            row += 21;
        };
        shortcut((shortcuts::name(1,L"Insert")).c_str(), ui::Text(L"Freeze / run", L"冻结 / 运行"));
        if (state.continuousHotkey)
            shortcut((shortcuts::name(13,L"Home")).c_str(), ui::Text(L"Record or freeze at 30 FPS", L"30 FPS 录制 / 冻结"));
        shortcut((shortcuts::name(2,L"Page Down")).c_str(), ui::Text(L"Advance one frame", L"推进一帧"));
        shortcut((shortcuts::name(6,L"Page Up")).c_str(), ui::Text(L"Replay recorded frame", L"回放下一帧"));
        if (state.rewind)
            shortcut((shortcuts::name(7,L"F11")+L" → F9").c_str(), ui::Text(L"Back one frame", L"回退一帧"));
        shortcut((shortcuts::name(3,L"F4")+L" → F5").c_str(), ui::Text(L"Save checkpoint", L"保存检查点"));
        shortcut((shortcuts::name(4,L"F8")+L" → F9").c_str(), ui::Text(L"Load checkpoint", L"读取检查点"));
        if (state.mouseToggle)
            shortcut((shortcuts::name(8,L"Ctrl + Insert")).c_str(), ui::Text(L"Switch mouse mode", L"切换鼠标模式"));
        if (state.cursorLockHotkey)
            shortcut((shortcuts::name(14,L"End")).c_str(), ui::Text(L"Lock / release mouse", L"锁定 / 释放鼠标"));
        shortcut((shortcuts::name(5,L"F10")).c_str(), ui::Text(L"Export movie", L"导出录像"));
        if (state.queuedMouse) {
            Label(dc, {14, row + 4, 298, row + 25}, (shortcuts::name(273,L"Num4")+L"/"+shortcuts::name(274,L"Num6")+L" X   "+shortcuts::name(275,L"Num8")+L"/"+shortcuts::name(276,L"Num2")+L" Y").c_str(), highlight);
            Label(dc, {14, row + 24, 298, row + 45}, (shortcuts::name(272,L"Num5")+ui::Text(L" Clear",L" 清除")).c_str(), muted);
        }
    }

    SetViewportOrgEx(dc, contents.x, contents.y, nullptr);
    SelectObject(dc, prior);
    if (regular)
        DeleteObject(regular);
    if (bold)
        DeleteObject(bold);
}

void DrawTelemetryPanel(HDC dc, const TelemetryHudState& state) {
    Fill(dc, {0, 0, panelWidth, telemetryHeight}, border);
    Fill(dc, {1, 1, panelWidth - 1, telemetryHeight - 1}, background);
    static HFONT font = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
        ui::Text(L"Segoe UI", L"Microsoft YaHei UI"));
    const auto prior = SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc, TRANSPARENT);
    Label(dc, {14, 6, 162, 32}, ui::Text(L"Gameplay monitor", L"游戏状态监视"), text);
    const auto progress = state.frame < 0 ? std::wstring(PhaseText(state.phase)) :
        ui::Text(L"Frame ", L"帧 ") + std::to_wstring(state.frame) + L" · " + ui::MovieTime(static_cast<unsigned>(state.frame));
    Label(dc, {161, 6, 298, 32}, progress.c_str(), accent, DT_RIGHT);
    if (state.player.valid)
        Label(dc, {22, 35, 291, 55}, MovementText(state.player.movement),
              state.player.movement == jp::MovementControl::Ready ? accent : highlight);
    if (state.cutsceneSkip != jp::CutsceneSkip::Inactive)
        Label(dc, {22, 57, 291, 77}, CutsceneText(state.cutsceneSkip, state.phase == HudPhase::Running), highlight);
    if (state.player.valid) {
        POINT priorOrigin{};
        OffsetViewportOrgEx(dc, 0, -35, &priorOrigin);
        DrawTelemetry(dc, state.player, state.ammoSpent, state.shotTiming, state.pickupCycle);
        SetViewportOrgEx(dc, priorOrigin.x, priorOrigin.y, nullptr);
    }
    const int ySpace = DrawMemory(dc, state.memory, 196) + 2;
    const auto space = state.totalMB ? std::to_wstring(state.freeMB) + L" / " + std::to_wstring(state.totalMB) + L" MB" : L"—";
    Label(dc, {22,ySpace,151,ySpace+20}, ui::Text(L"Virtual free / total", L"虚拟空间 可用/总计"), muted);
    Label(dc, {151,ySpace,291,ySpace+20}, space.c_str(), accent, DT_RIGHT);
    const int commandsTop = ySpace + 22;
    Label(dc, {22, commandsTop, 291, commandsTop + 18}, ui::Text(L"Processed script commands", L"已执行的脚本指令"), text);
    if (state.scriptCommands.empty()) {
        const auto* message = state.scriptCommandsEnabled ?
            ui::Text(L"Freeze and advance a frame to inspect", L"冻结后推进一帧即可查看") :
            ui::Text(L"Enable Show script commands in launcher", L"请在启动器中启用“显示脚本指令”");
        Label(dc, {22, commandsTop + 18, 291, commandsTop + 36}, message, muted);
    } else {
        int y = commandsTop + 18;
        std::size_t start = 0;
        while (y + 18 <= telemetryHeight && start <= state.scriptCommands.size()) {
            const auto end = state.scriptCommands.find(L'\n', start);
            const auto line = state.scriptCommands.substr(
                start, end == std::wstring::npos ? std::wstring::npos : end - start);
            Label(dc, {22, y, 291, y + 18}, line.c_str(), highlight);
            y += 18;
            if (end == std::wstring::npos)
                break;
            start = end + 1;
        }
    }
    SelectObject(dc, prior);
}
}

TasWindowLayout TasWindowPlacement::Update(HWND game, const ControlHudState& state, bool showTimeline) {
    RECT bounds{};
    if (IsIconic(game) || !GetWindowRect(game, &bounds)) {
        refreshAt_ = 0;
        return {};
    }
    const int full = PanelHeight(state, false);
    const int compact = PanelHeight(state, true);
    const auto now = GetTickCount64();
    if (now >= refreshAt_ || showTimeline != showTimeline_ || !EqualRect(&bounds, &gameBounds_) ||
        full != fullHeight_ || compact != compactHeight_) {
        DesktopSearch search{bounds, MonitorFromWindow(game, MONITOR_DEFAULTTONEAREST), full, compact, showTimeline};
        EnumDisplayMonitors(nullptr, nullptr, FindDesktopSpace, reinterpret_cast<LPARAM>(&search));
        layout_ = search.layout;
        TelemetryPlacement placement{bounds, layout_, {}};
        EnumDisplayMonitors(nullptr, nullptr, FindTelemetrySpace, reinterpret_cast<LPARAM>(&placement));
        if (!placement.bounds) {
            MONITORINFO info{};
            info.cbSize = sizeof(info);
            if (GetMonitorInfoW(search.gameMonitor, &info)) {
                const auto& work = info.rcWork;
                if (work.right - work.left >= panelWidth && work.bottom - work.top >= telemetryHeight) {
                    const auto right = std::clamp(bounds.right - desktopMargin, work.left + panelWidth, work.right);
                    const auto top = std::clamp(bounds.top + desktopMargin, work.top, work.bottom - telemetryHeight);
                    placement.bounds = RECT{right - panelWidth, top, right, top + telemetryHeight};
                }
            }
        }
        layout_.telemetry = placement.bounds;
        gameBounds_ = bounds;
        fullHeight_ = full;
        compactHeight_ = compact;
        showTimeline_ = showTimeline;
        refreshAt_ = now + 250;
    }
    return layout_;
}

ControlHud::ControlHud() {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW window{};
    window.lpfnWndProc = WindowProc;
    window.hInstance = instance;
    window.lpszClassName = windowClass;
    if (!RegisterClassW(&window) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return;
    window_ = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_APPWINDOW,
                              windowClass, ui::Text(L"Vice City TAS controls", L"《罪恶都市》TAS 控制台"), WS_POPUP, 0, 0, panelWidth, guideHeight,
                              nullptr, nullptr, instance, this);
}

ControlHud::~ControlHud() {
    if (window_)
        DestroyWindow(window_);
}

void ControlHud::Update(const ControlHudState& state, const std::optional<RECT>& bounds, bool compact, bool foreground) {
    if (!window_)
        return;
    const bool redraw = state != state_ || compact_ != compact;
    state_ = state;
    compact_ = compact;
    if (GetCapture() != window_)
        PositionTool(window_, SavedPanelBounds(bounds, L"Controls"), foreground, bounds_, visible_, topmost_);
    if (visible_ && redraw)
        InvalidateRect(window_, nullptr, FALSE);
    MSG message;
    while (PeekMessageW(&message, window_, 0, 0, PM_REMOVE))
        DispatchMessageW(&message);
}

LRESULT CALLBACK ControlHud::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (HandlePanelDrag(window, message, lParam, L"Controls"))
        return 0;
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    } else if (message == WM_MOUSEACTIVATE) {
        return MA_NOACTIVATE;
    } else if (message == WM_ERASEBKGND) {
        return 1;
    } else if (message == WM_PAINT) {
        const auto* hud = reinterpret_cast<const ControlHud*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(window, &paint);
        if (hud && dc)
            PaintPanel(window, dc, [&](HDC surfaceDC) {
                DrawPanel(surfaceDC, hud->state_, hud->compact_);
            });
        EndPaint(window, &paint);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

TelemetryHud::TelemetryHud() {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW window{};
    window.lpfnWndProc = WindowProc;
    window.hInstance = instance;
    window.lpszClassName = telemetryClass;
    if (!RegisterClassW(&window) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return;
    // A layered window passes pointer events through even when it falls back over the game.
    window_ = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_APPWINDOW | WS_EX_LAYERED,
        telemetryClass, ui::Text(L"Vice City TAS gameplay monitor", L"《罪恶都市》TAS 游戏状态监视"),
        WS_POPUP, 0, 0, panelWidth, telemetryHeight, nullptr, nullptr, instance, this);
    if (window_)
        SetLayeredWindowAttributes(window_, 0, 255, LWA_ALPHA);
}

TelemetryHud::~TelemetryHud() {
    if (window_)
        DestroyWindow(window_);
}

void TelemetryHud::Update(const TelemetryHudState& state, const std::optional<RECT>& bounds, bool foreground) {
    if (!window_)
        return;
    const bool redraw = state != state_;
    state_ = state;
    if (GetCapture() != window_)
        PositionTool(window_, SavedPanelBounds(bounds, L"Gameplay"), foreground, bounds_, visible_, topmost_);
    if (visible_ && redraw)
        InvalidateRect(window_, nullptr, FALSE);
    MSG message;
    while (PeekMessageW(&message, window_, 0, 0, PM_REMOVE))
        DispatchMessageW(&message);
}

LRESULT CALLBACK TelemetryHud::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (HandlePanelDrag(window, message, lParam, L"Gameplay"))
        return 0;
    switch (message) {
    case WM_NCCREATE: {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        break;
    }
    case WM_NCHITTEST: {
        RECT rect{};
        GetWindowRect(window, &rect);
        const auto y = static_cast<short>(HIWORD(lParam));
        return y >= rect.top && y < rect.top + 32 ? HTCLIENT : HTTRANSPARENT;
    }
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        const auto* hud = reinterpret_cast<const TelemetryHud*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        PAINTSTRUCT paint{};
        const auto dc = BeginPaint(window, &paint);
        if (hud && dc)
            PaintPanel(window, dc, [&](HDC surfaceDC) {
                DrawTelemetryPanel(surfaceDC, hud->state_);
            });
        EndPaint(window, &paint);
        return 0;
    }
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

namespace {
constexpr wchar_t timelineClass[] = L"VcTasTimeline";
constexpr RECT track{20, 34, timelineWidth - 20, 69};
constexpr RECT back{94, 237, 132, 264}, forward{138, 237, 176, 264},
               seekButton{182, 237, 245, 264}, markButton{251, 237, 323, 264}, checkpointButton{329, 237, 406, 264},
               recordButton{412, 237, 546, 264}, takeButton{94, 269, 198, 296},
               reviewButton{204, 269, 332, 296}, undoButton{338, 269, 446, 296},
               exportButton{452, 269, 546, 296};
constexpr UINT timelineShortcuts[]{VK_LEFT, VK_RIGHT, VK_RETURN};
constexpr std::size_t checkpointsPerPage = 8;
constexpr RECT previousCheckpoints{524, 68, 626, 89}, nextCheckpoints{524, 91, 626, 112};
constexpr RECT confirmName{448, 298, 530, 325}, cancelName{536, 298, 626, 325};
constexpr RECT renameButton{524, 116, 626, 158};

bool CanRename(const TimelineWindowState& state, LONG frame) {
    return state.seekingEnabled && !state.seek && !state.recording && !state.reviewing && !state.retaking &&
           std::binary_search(state.checkpoints.begin(), state.checkpoints.end(), frame);
}

constexpr RECT CheckpointCell(std::size_t index) {
    const auto cell = static_cast<LONG>(index);
    const LONG left = 14 + 255 * (cell % 2);
    const LONG top = 68 + 23 * (cell / 2);
    return {left, top, left + 247, top + 21};
}

constexpr LONG FrameAtX(LONG x, LONG length) {
    constexpr LONG width = track.right - track.left;
    return (std::clamp(x - track.left, 0L, width) * length + width / 2) / width;
}

constexpr LONG XAtFrame(LONG frame, LONG length) {
    return track.left + (length ? ((track.right - track.left) * frame + length / 2) / length : 0);
}

static_assert(FrameAtX(track.left, 100000) == 0 && FrameAtX(track.right, 100000) == 100000 &&
              FrameAtX(XAtFrame(420, 425), 425) == 420);

void DrawTimeline(HDC dc, const TimelineWindowState& state, const std::wstring& notice, bool alternate,
                  std::size_t checkpointPage) {
    Fill(dc, {0, 0, timelineWidth, timelineHeight}, border);
    Fill(dc, {1, 1, timelineWidth - 1, timelineHeight - 1}, background);
    static HFONT chineseFont = ui::SimplifiedChinese() ?
        CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                    CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI") : nullptr;
    HGDIOBJ original = SelectObject(dc, chineseFont ? chineseFont : GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc, TRANSPARENT);
    Label(dc, {14, 7, 200, 29}, ui::Text(L"Vice City TAS timeline", L"《罪恶都市》TAS 时间轴"), text);
    wchar_t progress[80];
    const auto time = ui::MovieTime(static_cast<unsigned>((std::max)(0L, state.current)));
    if (state.current < 0)
        swprintf_s(progress, ui::Text(L"%ld recorded frames", L"已录制 %ld 帧"), state.length);
    else if (state.selected >= 0 && state.selected != state.current && !state.reviewing)
        swprintf_s(progress, ui::Text(L"%ld / %ld · %ls · Sel. %ld", L"%ld / %ld · %ls · 已选 %ld"),
            state.current, state.length, time.c_str(), state.selected);
    else
        swprintf_s(progress, ui::Text(L"Frame %ld / %ld · %ls", L"帧 %ld / %ld · %ls"), state.current, state.length, time.c_str());
    Label(dc, {194, 7, timelineWidth - 14, 29}, progress, text, DT_RIGHT);

    Fill(dc, {track.left, 47, track.right + 1, 53}, surface);
    if (state.retaking && state.current > 0) {
        const auto x = XAtFrame(state.current, state.length);
        Fill(dc, {track.left, 47, x + 1, 53}, accent);
    }
    for (const auto frame : state.checkpoints) {
        if (frame <= state.length) {
            const auto x = XAtFrame(frame, state.length);
            Fill(dc, {x - 2, 43, x + 3, 57}, frame == state.selected ? accent : highlight);
        }
    }
    const auto first = checkpointPage * checkpointsPerPage;
    const auto end = (std::min)(first + checkpointsPerPage, state.checkpoints.size());
    for (auto i = first; i < end; ++i) {
        const auto frame = state.checkpoints[i];
        const auto cell = CheckpointCell(i - first);
        auto label = ui::Text(L"Frame ", L"帧 ") + std::to_wstring(frame);
        if (const auto it = state.names.find(frame); it != state.names.end())
            label += L" · " + it->second;
        else if (!frame)
            label += ui::Text(L" · Start", L" · 起点");
        Fill(dc, cell, state.selected == frame ? border : surface);
        Label(dc, cell, label.c_str(), state.selected == frame ? accent : text, DT_CENTER);
    }
    if (state.current >= 0 && state.current <= state.length) {
        const auto x = XAtFrame(state.current, state.length);
        Fill(dc, {x - 2, 38, x + 3, 47}, text);
    }
    if (state.selected >= 0) {
        const auto x = XAtFrame(state.selected, state.length);
        Fill(dc, {x - 1, 45, x + 2, 57}, accent);
    }

    Fill(dc, {14, 168, timelineWidth - 14, 231}, surface);
    if (state.retaking) {
        Label(dc, {22, 170, timelineWidth - 22, 229}, ui::Text(L"Replaying recorded inputs", L"正在回放已记录的输入"), accent);
    } else if (state.input) {
        const auto& input = *state.input;
        const auto heading = ui::Text(L"Frame ", L"帧 ") + std::to_wstring(input.frame) + L" · " +
            ui::MovieTime(static_cast<unsigned>(input.frame)) + ui::Text(L"    Mouse ", L"    鼠标 ") + input.mouse;
        const auto keys = ui::Text(L"Held ", L"按住 ") + input.held + ui::Text(L"    Pressed ", L"    新按下 ") + input.pressed;
        Label(dc, {22, 170, timelineWidth - 22, 190}, heading.c_str(), accent);
        Label(dc, {22, 190, timelineWidth - 22, 208}, keys.c_str(), text);
        if (!input.events.empty()) {
            const auto events = ui::Text(L"Events ", L"事件 ") + input.events;
            Label(dc, {22, 208, timelineWidth - 22, 226}, events.c_str(), muted);
        }
    } else {
        Label(dc, {22, 170, timelineWidth - 22, 229}, state.selected == 0 ?
              ui::Text(L"Frame 0 · 00:00 · starting checkpoint", L"第 0 帧 · 00:00 · 起点检查点") : ui::Text(L"Record or open a retake to inspect its inputs.", L"开始录像或续录后，可在此查看输入。"), muted);
    }
    const auto button = [&](RECT rect, const wchar_t* name, bool enabled) {
        Fill(dc, rect, enabled ? border : surface);
        Label(dc, rect, name, enabled ? text : muted, DT_CENTER);
    };
    if (state.checkpoints.size() > checkpointsPerPage) {
        button(previousCheckpoints, ui::Text(L"< Previous", L"< 上一页"), first != 0);
        button(nextCheckpoints, ui::Text(L"Next >", L"下一页 >"), end < state.checkpoints.size());
    }
    const bool selectable = state.selected >= 0 && !state.seek;
    button(renameButton, ui::Text(L"Name / Rename", L"命名 / 重命名"), CanRename(state, state.selected));
    button(back, L"\u22121", selectable && state.selected > 0);
    button(forward, L"+1", selectable && state.selected < state.length);
    button(seekButton, ui::Text(L"Seek", L"跳转"), selectable && state.seekingEnabled);
    button(markButton, ui::Text(L"Mark frame", L"标记帧"), selectable && state.seekingEnabled && state.selected > 0);
    button(checkpointButton, state.canSetStart ? ui::Text(L"Set start", L"设置起点") :
        ui::Text(L"Save state", L"保存状态"), state.canSetStart || (state.canAddCheckpoint && state.selected > 0));
    button(recordButton, state.recording ? ui::Text(L"Stop recording", L"停止录制") :
        ui::Text(L"Record from here", L"从此处录制"), state.recording || state.canRecord);
    button(takeButton, alternate ? ui::Text(L"Alternate ▾", L"分支 ▾") :
        state.hasAlternate ? ui::Text(L"Original ▾", L"原版 ▾") : ui::Text(L"Original", L"原版"), state.hasAlternate);
    button(reviewButton, state.reviewing ? ui::Text(L"Stop review", L"停止回放") :
        ui::Text(L"Play from here", L"从此处回放"),
        state.reviewing || (state.canReview && state.selected >= 0 && state.selected < state.length));
    button(undoButton, (std::wstring(ui::Text(L"Undo (",L"撤销 ("))+shortcuts::name(16,L"Ctrl+Z")+L")").c_str(), state.canUndo);
    button(exportButton, ui::Text(L"Export take", L"导出版本"), state.canExport);

    std::wstring status = notice;
    if (state.retaking)
        status = ui::Text(L"Frame controls become available when the target frame verifies.", L"目标帧通过校验后即可继续操作。");
    else if (state.seek)
        status = (state.loadArmed ? ui::Text(L"Press F9 to seek to frame ", L"按 F9 跳到第 ") :
                  ui::Text(L"Verifying through frame ", L"正在校验至第 ")) +
            std::to_wstring(*state.seek) + ui::Text(L"", L" 帧");
    else if (state.recording)
        status = ui::Text(L"Recording at 30 FPS. Home stops, Page Down steps once.", L"正以 30 FPS 录制。Home 停止，Page Down 单帧。");
    else if (state.reviewing)
        status = ui::Text(L"Reviewing at 30 FPS. Home stops.", L"正以 30 FPS 回放。按 Home 停止。");
    else if (state.needsRestore && status.empty())
        status = state.seekingEnabled ? ui::Text(L"Select a verified frame and click Record from here.", L"选择已校验帧，然后点击“从此处录制”。") :
                                      ui::Text(L"Use F8 then F9 to load a checkpoint.", L"按 F8、F9 读取检查点。");
    else if (status.empty())
        status = state.canSetStart ? ui::Text(L"Set your start or begin recording here.", L"设置起点或从此处开始录制。") :
            state.seekingEnabled ? ui::Text(L"Select a frame or checkpoint to work from.", L"选择要编辑的帧或检查点。") :
            state.canRecord ? ui::Text(L"Ready to record.", L"可以开始录制。") :
            ui::Text(L"Freeze in gameplay to use the timeline.", L"在游戏中冻结后即可使用时间轴。");
    Label(dc, {14, 301, timelineWidth - 14, 325}, status.c_str(), muted);
    SelectObject(dc, original);
}
}

TimelineWindow::TimelineWindow(HWND game, HWND volatile* namePanel) : namePanel_(namePanel), game_(game) {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW window{};
    window.lpfnWndProc = WindowProc;
    window.hInstance = instance;
    window.hCursor = LoadCursor(nullptr, IDC_ARROW);
    window.lpszClassName = timelineClass;
    if (RegisterClassW(&window) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS) {
        window_ = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                                  timelineClass, ui::Text(L"Vice City TAS timeline", L"《罪恶都市》TAS 时间轴"), WS_POPUP | WS_CLIPCHILDREN, 0, 0,
                                  timelineWidth, timelineHeight, nullptr, nullptr, instance, this);
    }
}

TimelineWindow::~TimelineWindow() {
    EndRename(false);
    if (window_) {
        RegisterShortcuts(false);
        DestroyWindow(window_);
    }
}

void TimelineWindow::RegisterShortcuts(bool registerKeys) {
    if (shortcuts_ == registerKeys)
        return;
    shortcuts_ = registerKeys;
    for (int i = 0; i < static_cast<int>(std::size(timelineShortcuts)); ++i) {
        if (registerKeys)
            shortcuts::reg(window_, i + 1, MOD_CONTROL | (timelineShortcuts[i] == VK_RETURN ? MOD_NOREPEAT : 0U),
                           timelineShortcuts[i]);
        else
            UnregisterHotKey(window_, i + 1);
    }
}

void TimelineWindow::BeginRename(LONG frame) {
    if (editor_ || !CanRename(state_, frame)) return;
    editingFrame_ = frame;
    editingAlternate_ = ViewedAlternate(state_.hasAlternate);
    const auto it = state_.names.find(frame);
    editor_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", it == state_.names.end() ? L"" : it->second.c_str(),
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_NOHIDESEL, 14, 298, 426, 27,
        window_, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!editor_) {
        SetForegroundWindow(game_);
        Notice(ui::Text(L"Cannot open the name field.", L"无法打开名称输入框。"));
        return;
    }
    RegisterShortcuts(false);
    SendMessageW(editor_, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    SendMessageW(editor_, EM_SETLIMITTEXT, checkpointNameLimit, 0);
    if (namePanel_) InterlockedExchangePointer(reinterpret_cast<void* volatile*>(namePanel_), window_);
    std::printf("checkpoint name editor open frame=%ld\n", frame);
    std::fflush(stdout);
    SendMessageW(editor_, EM_SETSEL, 0, -1);

    Notice(ui::Text(L"Enter saves, Esc cancels.", L"回车保存，Esc 取消。"));
    InvalidateRect(window_, nullptr, FALSE);
}

void TimelineWindow::EndRename(bool commit) {
    if (!editor_) return;
    wchar_t buf[checkpointNameLimit + 1]{};
    GetWindowTextW(editor_, buf, static_cast<int>(std::size(buf)));
    if (namePanel_) InterlockedExchangePointer(reinterpret_cast<void* volatile*>(namePanel_), nullptr);
    DestroyWindow(std::exchange(editor_, nullptr));
    std::printf("checkpoint name editor %s frame=%ld\n", commit ? "save" : "cancel", editingFrame_);
    std::fflush(stdout);
    Notice({});
    if (commit) {
        std::wstring name(buf);
        for (auto& c : name) if (c < 32) c = L' ';
        name.erase(0, name.find_first_not_of(L' '));
        name.erase(name.find_last_not_of(L' ') + 1);
        if (!name.empty() && IS_HIGH_SURROGATE(name.back())) name.pop_back();
        request_ = TimelineRequest{TimelineAction::Rename, editingFrame_, {}, editingAlternate_, name};
    }
    InvalidateRect(window_, nullptr, FALSE);
}

void TimelineWindow::Pump() {
    if (!window_)
        return;
    MSG message;
    while (PeekMessageW(&message, window_, 0, 0, PM_REMOVE)) {
        if (editor_ && message.hwnd == editor_ && message.message == WM_KEYDOWN) {
            if (message.wParam == VK_RETURN || message.wParam == VK_ESCAPE) {
                EndRename(message.wParam == VK_RETURN);
                continue;
            }
            if (message.wParam == 'A' && GetKeyState(VK_CONTROL) < 0) {
                SendMessageW(editor_, EM_SETSEL, 0, -1);
                continue;
            }
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

void TimelineWindow::Update(TimelineWindowState state, const std::optional<RECT>& bounds, bool foreground) {
    if (!window_)
        return;
    const bool changed = state != state_;
    if (state.checkpoints.size() > state_.checkpoints.size()) {
        const auto it = std::find(state.checkpoints.begin(), state.checkpoints.end(), state.selected);
        if (it != state.checkpoints.end()) checkpointPage_ = (it - state.checkpoints.begin()) / checkpointsPerPage;
    }
    state_ = std::move(state);
    if (editor_ && (!bounds || !foreground || !CanRename(state_, editingFrame_))) EndRename(false);
    checkpointPage_ = (std::min)(checkpointPage_, state_.checkpoints.empty() ? std::size_t{} :
        (state_.checkpoints.size() - 1) / checkpointsPerPage);
    if (GetCapture() != window_)
        PositionTool(window_, SavedPanelBounds(bounds, L"Timeline"), foreground, bounds_, visible_, topmost_);
    RegisterShortcuts(!editor_ && visible_ && foreground && state_.seekingEnabled);
    if (!visible_ || !foreground)
        request_.reset();
    if (changed && visible_)
        InvalidateRect(window_, nullptr, FALSE);
}

LONG TimelineWindow::SelectedFrame(LONG current, LONG length) const {
    return selection_ ? (std::min)(*selection_, length) : current < 0 && length ? length : current;
}

void TimelineWindow::FollowCurrent(std::optional<bool> alternate) {
    if (alternate) {
        alternate_ = alternate;
        checkpointPage_ = 0;
    }
    selection_.reset();
    Notice({});
}

void TimelineWindow::Notice(std::wstring message) {
    if (window_ && message != notice_) {
        notice_ = std::move(message);
        InvalidateRect(window_, nullptr, FALSE);
    }
}

std::optional<TimelineRequest> TimelineWindow::TakeRequest() {
    return std::exchange(request_, std::nullopt);
}

void TimelineWindow::Click(POINT point) {
    const auto selected = SelectedFrame(state_.current, state_.length);
    if (editor_) {
        if (PtInRect(&confirmName, point)) EndRename(true);
        else if (PtInRect(&cancelName, point)) EndRename(false);

        return;
    }
    if (!visible_ || state_.retaking) return;
    if (GetForegroundWindow() == game_ && PtInRect(&renameButton, point) && CanRename(state_, selected)) {
        BeginRename(selected);
        return;
    }
    if (GetForegroundWindow() != game_) {
        SetForegroundWindow(game_);
        Notice(ui::Text(L"Game refocused. Click again.", L"已切回游戏，请再次点击。"));
        return;
    }
    const bool alternate = ViewedAlternate(state_.hasAlternate);
    if ((state_.recording && PtInRect(&recordButton, point)) || (state_.reviewing && PtInRect(&reviewButton, point))) {
        request_ = TimelineRequest{TimelineAction::Stop, 0, {}};
        return;
    }
    if (state_.seek || state_.recording || state_.reviewing)
        return;
    if (PtInRect(&takeButton, point) && state_.hasAlternate) {
        alternate_ = !alternate;
        checkpointPage_ = 0;
        InvalidateRect(window_, nullptr, FALSE);
        return;
    }
    if (PtInRect(&undoButton, point) && state_.canUndo) {
        request_ = TimelineRequest{TimelineAction::Undo, 0, {}};
    } else if (PtInRect(&exportButton, point) && state_.canExport) {
        request_ = TimelineRequest{TimelineAction::Export, 0, {}, alternate};
    } else if (PtInRect(&reviewButton, point) && state_.canReview && selected >= 0 && selected < state_.length) {
        request_ = TimelineRequest{TimelineAction::Review, selected, {}, alternate};
    } else if (PtInRect(&markButton, point) && state_.seekingEnabled && selected > 0) {
        request_ = TimelineRequest{TimelineAction::MarkFrame, selected, {}, alternate};
    } else if (PtInRect(&checkpointButton, point) && (state_.canSetStart || (state_.canAddCheckpoint && selected > 0))) {
        request_ = TimelineRequest{TimelineAction::Checkpoint, state_.canSetStart ? 0 : selected, {}, alternate};
    } else if (PtInRect(&recordButton, point) && state_.canRecord) {
        request_ = TimelineRequest{TimelineAction::Record, (std::max)(0L, selected), {}, alternate};
    }
    if (request_) {
        Notice({});
        return;
    }
    if (selected < 0)
        return;
    const auto first = checkpointPage_ * checkpointsPerPage;
    const auto end = (std::min)(first + checkpointsPerPage, state_.checkpoints.size());
    if ((first && PtInRect(&previousCheckpoints, point)) ||
        (end < state_.checkpoints.size() && PtInRect(&nextCheckpoints, point))) {
        if (PtInRect(&previousCheckpoints, point))
            --checkpointPage_;
        else
            ++checkpointPage_;
        InvalidateRect(window_, nullptr, FALSE);
        return;
    }
    for (auto i = first; i < end; ++i) {
        const auto cell = CheckpointCell(i - first);
        if (PtInRect(&cell, point)) {
            selection_ = state_.checkpoints[i];
            const auto it = state_.names.find(*selection_);
            Notice(it == state_.names.end() ? L"" : it->second);
            return;
        }
    }
    RECT hitTrack{track.left - 4, track.top, track.right + 5, 66};
    if (PtInRect(&hitTrack, point)) {
        selection_ = FrameAtX(point.x, state_.length);
        LONG distance = 4;
        for (const auto frame : state_.checkpoints) {
            if (point.y < 43 || frame > state_.length)
                continue;
            const auto delta = std::abs(point.x - XAtFrame(frame, state_.length));
            if (delta < distance) {
                distance = delta;
                selection_ = frame;
            }
        }
    } else if (PtInRect(&back, point)) {
        selection_ = (std::max)(0L, selected - 1);
    } else if (PtInRect(&forward, point)) {
        selection_ = (std::min)(state_.length, selected + 1);
    } else if (PtInRect(&seekButton, point) && state_.seekingEnabled && GetForegroundWindow() == game_) {
        request_ = TimelineRequest{TimelineAction::Seek, selected, {}, alternate};
    } else {
        return;
    }
    Notice({});
}

LRESULT CALLBACK TimelineWindow::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    if (HandlePanelDrag(window, message, lParam, L"Timeline")) return 0;
    auto* timeline = reinterpret_cast<TimelineWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_APP + 291:
        if (timeline && timeline->editor_ && GetForegroundWindow() == timeline->game_) {
            const HWND box = timeline->editor_;
            if (lParam == WM_CHAR) {
                if (wParam == VK_RETURN || wParam == VK_ESCAPE) timeline->EndRename(wParam == VK_RETURN);
                else if (wParam == 1) SendMessageW(box, EM_SETSEL, 0, -1);
                else if (wParam == 22) SendMessageW(box, WM_PASTE, 0, 0);
                else if (wParam == VK_BACK || wParam >= 32) SendMessageW(box, WM_CHAR, wParam, 0);
            } else if (lParam == WM_KEYDOWN && (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_DELETE))
                SendMessageW(box, WM_KEYDOWN, wParam, 0);
        }
        return 0;
    case WM_CLOSE:
        if (timeline && timeline->editor_) timeline->EndRename(false);
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_HOTKEY:
        if (timeline && timeline->state_.seekingEnabled) {
            const auto button = wParam == 1 ? back : wParam == 2 ? forward : seekButton;
            timeline->Click({button.left, button.top});
        }
        return 0;
    case WM_LBUTTONDOWN:
        if (timeline)
            timeline->Click({GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(window, &paint);
        if (timeline && dc)
            PaintPanel(window, dc, [&](HDC surfaceDC) {
                DrawTimeline(surfaceDC, timeline->state_, timeline->notice_,
                    timeline->ViewedAlternate(timeline->state_.hasAlternate), timeline->checkpointPage_);
                if (timeline->editor_) {
                    Fill(surfaceDC, confirmName, border);
                    Fill(surfaceDC, cancelName, border);
                    SetBkMode(surfaceDC, TRANSPARENT);
                    Label(surfaceDC, confirmName, ui::Text(L"Save", L"保存"), accent, DT_CENTER);
                    Label(surfaceDC, cancelName, ui::Text(L"Cancel", L"取消"), text, DT_CENTER);
                    Fill(surfaceDC, {14, 268, timelineWidth - 14, 297}, background);
                    auto hint = std::to_wstring(timeline->editingFrame_) +
                        ui::Text(L"    Enter saves · Esc cancels · Clear to remove name", L"    回车保存 · Esc 取消 · 清空可删除名称");
                    SetBkMode(surfaceDC, TRANSPARENT);
                    Label(surfaceDC, {14, 268, timelineWidth - 14, 297}, hint.c_str(), accent, DT_CENTER);
                }
            });
        EndPaint(window, &paint);
        return 0;
    }
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

TrafficHud::TrafficHud() {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW window{};
    window.lpfnWndProc = WindowProc;
    window.hInstance = instance;
    window.lpszClassName = L"VcTasTraffic";
    if (!RegisterClassW(&window) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return;
    // A layered window passes pointer events through even when it falls back over the game.
    window_ = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_APPWINDOW | WS_EX_LAYERED,
        L"VcTasTraffic", ui::Text(L"Vice City TAS traffic", L"《罪恶都市》TAS 车流监视"),
        WS_POPUP, 0, 0, 400, 320, nullptr, nullptr, instance, this);
    if (window_)
        SetLayeredWindowAttributes(window_, 0, 255, LWA_ALPHA);
}

TrafficHud::~TrafficHud() {
    if (window_)
        DestroyWindow(window_);
}

void TrafficHud::Update(std::vector<std::wstring> lines, bool visible) {
    if(!window_) return;
    RECT area{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
    const LONG height=static_cast<LONG>(lines.size())*21+22;
    std::optional<RECT> placement;
    if(visible) placement=RECT{area.left+10,area.top+50,area.left+410,area.top+50+height};
    if(GetCapture()!=window_)
        PositionTool(window_,SavedPanelBounds(placement,L"Traffic"),true,bounds_,visible_,topmost_);
    if(lines!=lines_) {
        lines_=std::move(lines);
        InvalidateRect(window_,nullptr,FALSE);
    }
    MSG message;
    while (PeekMessageW(&message, window_, 0, 0, PM_REMOVE))
        DispatchMessageW(&message);
}

LRESULT CALLBACK TrafficHud::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (HandlePanelDrag(window, message, lParam, L"Traffic"))
        return 0;
    switch (message) {
    case WM_NCCREATE: {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        break;
    }
    case WM_NCHITTEST: {
        RECT rect{};
        GetWindowRect(window, &rect);
        const auto y = static_cast<short>(HIWORD(lParam));
        return y >= rect.top && y < rect.top + 32 ? HTCLIENT : HTTRANSPARENT;
    }
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        const auto* hud = reinterpret_cast<const TrafficHud*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        PAINTSTRUCT paint{};
        const auto dc = BeginPaint(window, &paint);
        if (hud && dc)
            PaintPanel(window, dc, [&](HDC surfaceDC) {
                RECT area{};
                GetClientRect(window,&area);
                Fill(surfaceDC,area,background);
                SetBkMode(surfaceDC,TRANSPARENT);
                auto old=SelectObject(surfaceDC,GetStockObject(DEFAULT_GUI_FONT));
                LONG y=9;
                for(size_t i=0;i<hud->lines_.size();++i,y+=21) {
                    if(i==0 || i==4 || i==8) Fill(surfaceDC,{6,y,area.right-6,y+21},surface);
                    Label(surfaceDC,{14,y,area.right-12,y+21},hud->lines_[i].c_str(),
                        i==0 || i==4 || i==8 ? accent : text);
                }
                SelectObject(surfaceDC,old);
            });
        EndPaint(window, &paint);
        return 0;
    }
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
