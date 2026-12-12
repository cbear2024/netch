# Netch Native — V3.0.0

独立的 C++20 / Qt 6 / Qt Quick 客户端和网络基础，采用渐进迁移。Qt 客户端使用已运行的 netfilter2，通过 Redirector 转发所选游戏主程序的新建 TCP / UDP 流量。

已实现：

- Qt Quick Controls 游戏工作台、多订阅 / 多节点管理、协议能力、事件监测、深浅主题和设置页面。
- 我的游戏：启动自动扫描 Steam 多磁盘库、Epic 清单和常见游戏安装记录；手动选择 `.exe` 添加、搜索 / 去重 / 移除、选择持久化，独立扫描进程和虚拟化卡片。
- 机场订阅 HTTP(S) 更新、本地文件导入，支持链接 / Base64、Clash YAML / JSON、sing-box JSON；独立订阅进程、自定义 User-Agent、流量 / 到期元数据、节点搜索与选择持久化、更新失败保留旧节点。
- 节点真实 HTTP(S) 连接测试：单节点 / 筛选列表批量、自定义地址、取消、真实耗时 / 失败原因与过期状态；独立测试核心，不重启当前连接。见 [测量含义和验证](../docs/native-latency.md)。
- 18 项协议目录和数据平面能力选择；主流协议单节点配置生成及 `sing-box check` 校验。
- 独立 worker 管理 sing-box，真实执行 SOCKS5 UDP Associate 就绪握手、超时、异常退出、停止和 Windows Job Object 子进程回收。
- Boost.Asio / Windows IOCP 的异步原生 Direct UDP 传输；有界发送准入、IPv4 / IPv6、空数据报、固定源端口、取消和排空。
- 原生异步 SOCKS5 UDP Associate / 认证 / 控制连接监测，按目标地址族最多维护两个关联，共享发送预算。
- 受控 TCP CONNECT 转发，双栈仅监听回环，支持 TCP FIN 半关闭；替代旧的分离线程。
- Redirector UDP 回调仅复制并准入有界数据；DNS 关联复用、事务 ID/原目标/可变长选项恢复、会话代际、冷却重建、空闲回收及停止排空。
- Windows 可取消异步 DNS，部分初始化/规则失败回滚；停机先关闭注入屏障并排空 I/O，再释放驱动 API。
- 不依赖 Qt 的有界队列、RAII 缓冲池、UDP 会话代际/空闲清理、MTU 预算和 SOCKS UDP 编解码。
- Stream / Datagram / IP Tunnel 独立接口。WireGuard、OpenVPN、MASQUE 等三层能力未接线，不会假装支持。

待验收或实现：游戏联机与反作弊专项验证、独立 WFP / Wintun 与三层协议适配、旧版订阅批量迁移 / 自动更新 / 远程 provider、STUN/NAT 探测、路由管理、多级中继、网络切换/黑洞探测、分片重组和 FEC。

**大数据报限制：** 原生适配器在受控代理上通过 65,400 字节 UDP 测试；本地测试的官方 sing-box 1.14.8 没有完成同尺寸转发，真实核心正向测试覆盖 0/2/4,096/12,000 字节。SOCKS 封装还占用 UDP 负载预算，当前不支持 SOCKS FRAG 重组。因此不能声称现阶段已经满足任意最大合法数据报的端到端转发。详见 [阶段 02 记录](../docs/native-phase2.md)。

源码审查、协议状态和迁移顺序见 [重构方案](../docs/native-refactor.md)，验收步骤见 [测试计划](../docs/native-validation.md)，本次实际结果见 [验证记录](../docs/native-validation-results.md)。

## 构建

Windows 的 SOUI4 客户端使用 [XML 页面布局](src/soui/ui/main.xml) 和 [XML 主题](src/soui/ui/theme.xml)，由 [C++ 界面控制器](src/soui/MainWindow.cpp) 接入既有游戏、订阅和网络服务。它与 Qt Quick 入口使用同一份游戏库、订阅和设置。

在 Qt 对应的 MinGW 工具链、CMake 和 Ninja 已加入 PATH 的 PowerShell 中构建 SOUI4 版：

```powershell
cd Native
./build-soui4.ps1
$boost = ./bootstrap-boost.ps1
cmake --preset desktop -DNETCH_BUILD_SOUI4=ON -DNETCH_BUILD_ASIO=ON -DNETCH_BUILD_REDIRECTOR=ON `
  "-DNETCH_SOUI4_SOURCE_DIR=$PWD/../.tools/soui-4.7.0.1" "-DNETCH_SOUI4_BUILD_DIR=$PWD/out/soui4-sdk" "-DBOOST_ROOT=$boost"
cmake --build --preset desktop
ctest --preset desktop
cmake --install out/desktop --prefix "$PWD/out/package-soui4"
```

启动安装目录中的 `bin/NetchSoui.exe`。主 Qt Quick 入口为 `bin/Netch.exe`。

Windows x64，CMake ≥ 3.24，C++20 工具链，Ninja。桌面版需要 Qt ≥ 6.8（Core / Network / Quick / QuickControls2 / Test）。Qt 与编译器必须 ABI 兼容。桌面版首次配置通过固定 SHA-256 下载 yaml-cpp 0.8.0；纯逻辑 / 网络构建不依赖它。

```powershell
cd Native
# 无 Qt 的基础测试
cmake --preset core
cmake --build --preset core
ctest --preset core

# Qt SDK 加入 CMAKE_PREFIX_PATH；在对应的 MSVC / MinGW 环境中执行
cmake --preset desktop -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64
cmake --build --preset desktop
ctest --preset desktop
cmake --build out/desktop --target netch_desktop_qmllint
cmake --install out/desktop --prefix "$PWD/out/package"
```

原生 UDP 可单独构建，不依赖 Qt。用 vcpkg 安装 `boost-asio`，或传入完整 Boost 头文件路径：

```powershell
cmake --preset core -DNETCH_BUILD_ASIO=ON -DBOOST_ROOT=C:/Libraries/boost_1_87_0
cmake --build --preset core
ctest --preset core
```

构建更新后的 Redirector（仅构建，不加载驱动），并运行驱动 API 替身测试：

```powershell
./bootstrap-boost.ps1
cmake --preset core -DNETCH_BUILD_ASIO=ON -DNETCH_BUILD_REDIRECTOR=ON -DBOOST_ROOT="$PWD/../.tools/boost_1_87_0"
cmake --build --preset core
ctest --preset core
py tests/network_integration.py --test out/core/netch_network_tests.exe --redirector out/core/netch_redirector_tests.exe --core C:/Netch/bin/sing-box.exe
```

现有 `build.ps1` 在编译 Redirector 时准备固定 SHA-256 校验的 Boost 1.87.0 头文件；手动 MSBuild 可先运行 bootstrap，或传入 `/p:BoostRoot=...`。源码中的旧 `Redirector/SocksHelper.cpp`、`DNSHandler.cpp` 保留用于迁移对照，已不在有效构建中。新 ABI 增加版本/UDP 丢包计数导出，原有参数编号保持不变；运行中配置修改会被拒绝，需要先停止再修改。

`NETCH_BUILD_ASIO` 默认关闭，便于先验证纯逻辑。构建可运行游戏加速的桌面包时，启用 `NETCH_BUILD_ASIO=ON` 与 `NETCH_BUILD_REDIRECTOR=ON`，并提供 Boost 头文件。Windows 上由 Asio 使用 IOCP，原生转发模块由 Redirector 调用。

## 运行

在「我的游戏」选中已定位主程序的游戏，在「节点管理」选好节点，然后点击「开始加速」。会话按完整程序路径匹配，应用监听计数显示在「连接监测」。匹配到仓库内标注 UU 的网段快照时，默认把命中网段的 TCP/UDP 连接交给所选节点，其余目标直连。游戏详情中的「使用 UU 网段」可切换为按进程全量转发。部分游戏没有对应快照，使用按进程全量转发。规则来自安装包中的 `Storage/mode/TUNTAP` 对应文件，覆盖范围随快照而定。建议在开启转发后启动游戏或重新连接。Windows 版使用已运行的 netfilter2，如经典版正在加速，先结束该会话再启用。

在游戏详情点击「导入规则」可为当前游戏使用自定义 JSON。规则按顺序匹配，第一条命中生效。一条规则中的 `network`、`cidrs`、`ports` 同时满足才命中，同一列表内任意一项匹配即可。每条规则至少指定其中一个条件。`action` 和 `fallback` 使用 `proxy` 或 `direct`。以下网段仅为文档示例，请替换成游戏的实际目标。

```json
{
  "version": 1,
  "fallback": "direct",
  "rules": [
    { "network": "udp", "cidrs": ["203.0.113.0/24"], "ports": ["27000-27050"], "action": "proxy" },
    { "network": "tcp", "cidrs": ["203.0.113.25/32"], "ports": ["443"], "action": "proxy" }
  ]
}
```

将 `Netch.exe`、`NetchWorker.exe`、`NetchSubscription.exe`、`NetchGameScan.exe`、`NetchLatency.exe` 和部署后的 Qt 运行库放在同一目录。「我的游戏」启动自动扫描，也可手动选择游戏程序添加，范围与验证见 [游戏库说明](../docs/native-games.md)。设置中选择可信的 sing-box Windows x64 二进制，在「节点管理 → 添加订阅」填写机场链接，更新后可测试连接并选择节点；也可导入订阅文件或 `profiles/direct.json`。自定义单节点保留 `{name, protocol, outbound}` 格式，`outbound` 使用该版本 sing-box 的配置结构。示例中的域名、UUID、密钥和口令必须替换。格式边界与验证结果见 [机场订阅说明](../docs/native-subscriptions.md)。

主流协议目前能生成配置，不等于已验证服务端互通。每次连接先让实际核心 `check`，再验证本地 UDP Associate；这个结果不能证明远端 UDP 可达或游戏已接管。新客户端默认不提权，不添加路由，不自动下载或运行代理核心。

订阅库以原子替换方式保存到 Qt `AppLocalDataLocation`，通常为 `%LOCALAPPDATA%/Netch/NetchNative/subscriptions.json`；连接前将选中节点写入 `node.json`。订阅 token 与节点凭据为当前用户目录中的明文配置。运行配置使用 worker 私有临时目录，正常退出删除；同一用户下的其他进程仍可能访问。尚未读取或改写经典版的 `data/settings.json`。

测试版界面渲染：

```powershell
$env:QT_QPA_PLATFORM = 'offscreen'
$env:QT_QPA_FONTDIR = 'C:/Windows/Fonts'
$env:QT_QUICK_BACKEND = 'software'
./out/desktop/Netch.exe --render ./out/desktop/preview.png
# 检查其他页面/深色主题：追加 --render-page 0..4 或 --render-dark
# 使用本地订阅夹具渲染：追加 --render-import <文件绝对路径>；数据仅保存在临时目录
```

真实核心回环/生命周期验证（仅访问回环地址，不加载驱动）：

```powershell
py -m pip install psutil
py tests/worker_integration.py --worker out/desktop/NetchWorker.exe --core C:/Netch/bin/sing-box.exe --cycles 10
```

沿用仓库 GPLv3；Qt、Boost、sing-box 及其依赖遵守各自许可证。发布时需要一并审核与分发第三方声明。
