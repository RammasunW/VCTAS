# AI troubleshooting prompt / AI 故障排查提示词

Use this prompt with the release guide and known issues. Review logs for personal paths and other private information before sharing. Send a small relevant excerpt first. Share game files, full snapshots, and recordings only if you choose to and have permission.

## English prompt

I am using VCTAS with the original Japanese Capcom 2004 PC executable. The WinForms launcher calls launch-jp.ps1 to stage each run. The x86 tas-probe.exe and tas-jp-probe.dll control the frame boundary, input, and verification. A separately installed savestate provider restores the snapshot. A VCTAS movie contains frames of input and verification data. New takes may have a pre-world RNG sample. Assisted replay can correct RNG and logs adjustments. Gameplay mismatches should still stop replay.

My release version, game and plugin setup, provider version or hashes, launch mode, and relevant options are [fill in]. Steps to reproduce and expected versus actual behavior are [fill in]. The first failing frame, checkpoint, mission and script offset or exception address are [fill in]. Here are the relevant lines from control logs, savestate.log, and corrections.log if available [paste excerpt].

Identify which subsystem the evidence points to and what remains unknown. Explain what to compare between strict frame-zero replay and a checkpoint replay. Suggest the smallest reversible diagnostic or fix and how to test it separately. Keep the original movie and checkpoints intact. If examining source, use the matching release revision and identify relevant files and symbols. Do not infer that matching gameplay hashes validate graphics or that different RNG proves the cause of a gameplay mismatch.

## 简体中文提示词

我使用 VCTAS 与 2004 年 Capcom 日版《罪恶都市》原版 PC 程序。WinForms 启动器调用 launch-jp.ps1 准备运行目录。x86 版 tas-probe.exe 和 tas-jp-probe.dll 控制逐帧边界、输入与校验。外部即时存档工具负责恢复快照。VCTAS 录像保存逐帧输入和校验数据。新录像可能保存世界更新前的 RNG 状态。辅助回放可校正 RNG 并记录校正，玩法不匹配时仍应停止。

版本、游戏插件与设置、即时存档工具的版本或哈希、启动模式及选项为〔填写〕。复现步骤、预期和实际结果为〔填写〕。首个失败帧、检查点、任务名与脚本偏移或崩溃地址为〔填写〕。相关 control 日志、savestate.log 及 corrections.log 片段为〔粘贴〕。

请根据证据判断应排查哪个模块并说明未知因素。比较从第 0 帧严格回放和从检查点回放的结果，给出最小且可撤销的诊断或修复，以及在独立构建中验证的方法。保留原录像和存档。若需要分析源码，请使用对应发行版并指出相关文件与函数。不要将玩法哈希一致视作画面正确，也不要仅凭 RNG 不同就认定它导致了玩法分歧。

Project source / 项目源码: https://github.com/RammasunW/VCTAS
