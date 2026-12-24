# PCJ Lab (JP)

Enable **Traffic and RNG monitor** and **Road View**. They update live during normal play, recording and replay. The verifier hides the traffic panel and continues logging. Each snapshot resets the local frame counter. Use the retail tick to correlate traces across restores.

- The numbers after “if selector starts at” are possible first RNG draws in the next update, counted from 1. Assumes unchanged loaded weights, recent zone and seed progression. No number means no hit in the first 24 offsets or missing data. A change of zone or earlier RNG consumers can change the result.
- In traffic.log, bit i in next-start-mask means draw i+1. predict-pcj is computed before the selector runs. Its value is the projected model draw. predict-road is a possible road point before the node rate draw. Its value is the predicted low nibble and class is the road cap. Later checks may reject the vehicle or move it into lane.
- ADDED means observed world insertion. The latest status persists for up to 90 ticks. Road View labels visible projected PCJs by distance, including existing bikes. It may skip short events. No RNG writes or spawn changes.

开启「车流与随机数监视器」及 Road View，正常游戏、录制和回放均可实时查看，无需暂停。后台验证时监视面板隐藏，日志继续写入。每次快照后重新计帧，跨存档请用游戏计时帧对照。

数字表示下一帧若从第几次随机数调用开始选车，可能抽到 PCJ。只检查前 24 次，假设区域、权重和随机数序列不变。ROAD CANDIDATE 表示道路候选点，仍可能被拒绝。ADDED 表示已加入世界。状态最多保留 90 帧。黄色距离标签也会标出现有 PCJ。

# Traffic Lab • JP Capcom 2004

Enable **Traffic and RNG monitor**. Freeze with Insert or play a recording. Drag the title to move the panel. Ctrl+F10 toggles desktop panels during authoring. Background verification writes traffic.log without showing this panel. Disable the checkbox to skip the five traffic hooks. The original Focus Lab is unchanged.

- T is the retail timer frame. The seed and counts cover the last observed main-thread update. A frozen snapshot has zero draws. Next RNG is the next raw value if there is no reseed. It does not predict who consumes it.
- Traffic counts calls in the vehicle generation range. Road, ped path, audio and streaming cover specific known call sites, not whole subsystems. Other draws are included in the total.
- Last choice and World add persist independently, with draw number and timer. An add is a world insertion, not proof the rider survived or is visible. The last choice can fail or be replaced. The model list covers JP IDs 130–236 with streaming state 1. It includes special vehicles and does not guarantee normal traffic eligibility.
- Demand shows 11 counters in class order. Watch class 8 against other locally eligible classes. Cooldown counts qualifying streaming updates, not simulation frames. Negative means the timer gate is open. Bike ≥ is the last observed civilian class cutoff. It can be stale when changing zones.
- In the observed stock JP bike pool [191,193,198], a class 8 streaming pick uses floor(raw*3/32768). PCJ needs 0–10922 at this specific draw. Already loaded models need no request. Try small input changes before a pick, then compare the actual stream-pick, request and state events. Prefer an area with a low bike cutoff and enough room for traffic. Waiting or turning the camera is not guaranteed to shift the required draw.
- The monitor does not edit inputs, RNG, model data or traffic. No search or forced spawn. Existing assisted replay options are separate. Do not treat a checkpoint restore as full verification.

## Trace reference

traffic.log in each run uses a 1-based observed update sequence. Only uninterrupted replay from zero maps this directly to movie frames. After seeks or retries use timer and event order. Check hooks=31, overflow=0 and lost=0. RNG sites are CALL addresses. Seed is after the draw. A non-RNG event carries the latest draw ordinal. road-search combines consecutive candidate draws, with firstDraw, final draw, count in value and lastNode. It does not identify every rejection reason.

JP-only observation points in traffic_probe.inl and jp_probe.cpp. All five additional CALL redirects check their expected targets and forward the original arguments and result.
- 409C73 and 40B74F to 426DD0 observe regular and bulk streaming picks. 409CA8 to 40E6B0 observes regular requests. 426DE0 draws a pool index. 4270E8 draws a class for the separate class selector.
- 427346 to 426EE0 observes the returned traffic choice. 426EF7 tests police/gang thresholds. 426FAF picks a civilian class. 427039 picks a loaded model using cumulative frequencies and a strict greater-than comparison. 43867F chooses candidate nodes. 427703 checks the low four bits against the lower node spawn rate. 42911B to 4DAD60 observes world addition.
- Tables 9755B0/971C40 hold class pool counts/IDs, 975E24/A0CE00 loaded counts/IDs, A0A434 cumulative weights, A09E78 demand, 6F4764 cooldown and 94ADE0 + 20*ID streaming state. The observer uses a 64-update queue and at most 96 events per update. The paired probe and controller use mapping 70. Build with build.cmd from Visual Studio x86 Native Tools.

## 中文说明

勾选“车流与随机数监视器”，按 Insert 冻结或回放录像。拖动标题移动面板。后台校验仅写入运行文件夹的 traffic.log。取消勾选可停用新增的五个观测点。

T 是游戏计时帧。下一随机数表示未重新设种时的下一次抽取，无法保证由车辆加载消耗。需求按类别 0 到 10 排列，摩托车为第 8 类。冷却按符合条件的加载更新计算，负数表示冷却结束。摩托阈值取最近一次普通车流抽取时的值，跨区后可能暂时过时。已加载载具包括特殊车辆，不保证均可生成。

原版日版观测到的摩托候选顺序为 PCJ、Freeway、Sanchez。第 8 类加载抽取时，随机值 0 到 10922 选中 PCJ。可在抽取前存档，微调镜头或等待几帧，检查 stream-pick、request 及 state=1。已加载时无需重复请求。抽选成功不代表生成成功，以 add 事件为准。监视器不修改随机数或强制刷车。日志序号只在从零连续回放时直接对应录像帧。
## Placement Lab

Road possible at means a hypothetical selector start passed a local simulation of up to 500 road draws, node rate, non-boat type, lane and route cost below 150. Model only means no confirmed road opportunity in the forecast, including missing query history. Query direction and radius reuse the latest matching phase within eight ticks. Player position, loaded models and zone are estimates for the next update. Collision, final visibility, ground and traffic changes can still veto a candidate. The real selector start is unknown. Stage 4 means no road, 5 rate, 6 boat, 7 lane, 8 route, 9 possible, 10 endpoint details and 11 route cost. No game state edits.

Road possible at 表示若从这些随机数序号开始抽车，预测道路、刷新率、陆路、车道和路线距离检查可能通过。Model only 表示仅有车型预测或道路数据不足。尚未检查碰撞、最终可见性和地面高度，不能保证刷车。位置、方向和区域可能变化。无需暂停。

Test clip 1515 frames. 105 selections, 86 predicted rejections, 10 unknown and 9 candidates including the sole insertion. Across all hypothetical starts 80 frames showed opportunities. This is one clip only.
