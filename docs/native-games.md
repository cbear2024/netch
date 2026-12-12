# 我的游戏：自动扫描与手动添加

2026-12-08。Qt 客户端已移除原来的四张固定测试卡片，改为持久化的本机游戏库。正常启动后自动扫描，也可在「我的游戏 → 扫描游戏」刷新。没有检测到游戏时显示空状态。

## 扫描范围

- Steam：从当前用户 / 本机的 Steam 注册表及默认安装路径定位客户端，读取新旧 `libraryfolders.vdf`，支持多磁盘游戏库；读取 `appmanifest_*.acf` 的名称、appid、安装子目录和 FullyInstalled 状态位。需要实际安装目录存在，排除缺失目录、未安装项目、清单 id 不匹配和 Steamworks 公共运行库。
- Epic：读取 ProgramData 下 `.item` 安装清单，核对 `InstallLocation`、`LaunchExecutable` 与 `bIsIncompleteInstall`；要求主程序存在、具有 PE 签名且位于安装目录内部。
- Windows 安装记录：读取 HKCU / HKLM（含 WOW6432Node）的卸载登记，识别战地、GTA、PUBG、CS2、Apex、彩虹六号、无畏契约、英雄联盟等已知游戏名称。需要找到实际游戏程序；不会把所有已安装软件都作为游戏添加。EA / Ubisoft / 战网等游戏如果有可识别的安装记录，可以通过此路径发现。

不遍历整个磁盘。Steam 与 Epic 的本地格式并非统一 Windows 游戏目录；未注册的绿色游戏、部分启动器、UWP / Xbox 受保护目录和单独下载的安装包未必自动识别。它们可选择可访问的游戏 `.exe` 手动添加。Steam 清单可能包含平台应用，当前不读取二进制 appinfo 来完整区分游戏与工具，可在游戏库中移除不需要的项目。

程序定位优先使用已知游戏文件名和常见目录，例如 `bf1.exe`、`GTA5.exe`、`game/bin/win64/cs2.exe`、`TslGame/Binaries/Win64/TslGame.exe`。其余在已确认安装目录内进行有界搜索，避开安装器、崩溃报告器、反作弊、运行库和辅助目录，不跟随子目录符号链接 / junction。主程序无法明确定位时，Steam 安装条目仍保留并标为「安装目录已确认 · 可手动指定程序」，不会假设启动器就是游戏进程。

## 手动添加与管理

「我的游戏 → 手动添加」选择游戏主程序，填写显示名称后确认。扫描组件只读取文件、检查 `.exe` 后缀和 MZ / PE 签名，不执行程序，也不解析快捷方式或运行安装器。签名检查用于排除明显错误文件，不是完整 PE 校验或可运行性证明。

同一主程序或安装目录会合并；在已识别游戏目录中手动指定主程序会绑定到该条目。游戏名称和选择持久保存；平台移动安装位置后，通过稳定的平台标识更新路径并保留选择 / 自定义名称。重新启动后路径状态先显示「待扫描确认」，扫描后再显示实际结果；失效路径保留在库中提示修复或移除。

可以按游戏名称 / 来源搜索，点选卡片查看路径和相关规则。「移除」仅删除游戏库条目，保留安装文件；自动发现条目会记录排除标识，下一次扫描不重新添加，仍可手动添加回来。相关 Netch 规则目前只作发现与展示，不在此步骤加载驱动或宣称已接管游戏。

## 模块和边界

`netch_game_scan.exe` 使用 Qt Core，独立进程读取注册表、清单和程序文件；UI 通过 stdin/stdout JSON 发命令、收结果，扫描时仍可使用其他页面。扫描内部软时限 20 秒、父进程终止上限 30 秒；单目录查找最多 4,000 个条目、递归 4 层、最多 64 个 Steam 库、每库 / 清单目录最多 4,096 个清单。达到预算时保留已发现的结果并提示可手动添加；异常 / 超时时保留原库。

游戏库保存到 Qt AppLocalDataLocation 下 `games.json`，通常为 `%LOCALAPPDATA%/Netch/NetchNative/games.json`，最多 2,048 条、8 MiB，使用 QSaveFile 原子替换；格式损坏时停止写入并保留原文件。选择和排除列表一并保存。游戏卡片使用虚拟化 GridView，避免为整个大游戏库同时创建卡片。安装包附带现有 `Storage/mode` 规则副本，经典版规则文件不被修改。

## 本次验证

- 8 组 CTest 全部通过。新增 GameLibrary 测试覆盖 Steam 多库、新旧 VDF、中文路径、下载中 / 缺失 / 越界目录、Epic 未完成清单、注册表候选过滤、手动签名检查、去重、选择与名称恢复、移动目录、移除排除、缺失文件和保存失败回滚。
- AppController 流程通过真实子进程验证手动添加、重复更新名称、失败保留、重启恢复、移除后文件保留、损坏库保护。
- 本机扫描实际发现 5 个安装项目（Steam 4、Epic 1）；仅检查本地登记和文件，未运行游戏。此数量不是其他电脑的预期结果，也不代表游戏加速验收。
- 独立 scanner 的集成测试覆盖 stdin 请求、主程序检查和已有路径核对；打包后的可执行文件在不含 Qt SDK 的 PATH 下再次验证。
- QML lint 无警告；空状态、手动添加和深浅主题通过离屏渲染。`--render-game <exe绝对路径>` 仅向截图运行的临时游戏库添加测试条目。

```powershell
ctest --test-dir Native/out/desktop-qt --output-on-failure
py Native/tests/game_scan_integration.py --worker Native/out/desktop-qt/netch_game_scan.exe
cmake --build Native/out/desktop-qt --target netch_desktop_qmllint
```

格式参考：[Steam 文本清单结构](https://reverseengineering.wiki/index.php/Format%3ASteam_client_data_files)、[Epic 本地清单位置](https://dev.epicgames.com/documentation/en-us/unreal-engine/multiple-launcher-unreal-engine-installs)。
