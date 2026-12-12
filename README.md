<p align="center">
  <img src="Native/src/app/netch.svg" width="128" alt="Netch logo" />
</p>

<h1 align="center">Netch V3.0.0</h1>

<p align="center">
  Windows x64 原生 C++ / Qt 6.8 游戏与全场景代理加速工作台<br />
  Native C++20 / Qt Quick proxy &amp; game accelerator for Windows, optimized for low-latency UDP relay.
</p>

<p align="center">
  <a href="https://github.com/cbear2024/netch/actions/workflows/native.yml"><img src="https://github.com/cbear2024/netch/actions/workflows/native.yml/badge.svg?branch=main" alt="Native CI" /></a>
  <a href="https://github.com/cbear2024/netch/releases"><img src="https://img.shields.io/github/v/release/cbear2024/netch?style=flat-square" alt="Release" /></a>
  <img src="https://img.shields.io/badge/version-V3.0.0-brightgreen?style=flat-square" alt="Version V3.0.0" />
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPLv3-blue.svg?style=flat-square" alt="GPLv3" /></a>
  <img src="https://img.shields.io/badge/platform-Windows%20x64-0078D6?style=flat-square" alt="Windows x64" />
</p>

> [!IMPORTANT]
> 这是 Netch 的社区维护分支（当前版本 **V3.0.0**），并非 NetchX 官方发行版。部分全局/驱动接管模式需要管理员权限来加载网络驱动和修改系统路由。

当前维护者：[@cbear2024](https://github.com/cbear2024) · 项目地址：[cbear2024/netch](https://github.com/cbear2024/netch)

## 主要特性

- **全新原生 C++ / Qt 6.8 桌面工作台**：集成首页、节点管理、实时加速监测、游戏库与设置中心五大工作区，支持深浅双色主题与自适应高 DPI 布局。
- **独立安装包与便携运行**：提供支持手动选择安装路径的单文件安装器 `NetchSetup-3.0.0-x64.exe`（支持桌面/开始菜单快捷方式及标准卸载）与开箱即用的便携压缩包 `Netch-v3.0.0-win-x64.zip`。
- **游戏 + 平台联合加速**：支持自动扫描 Steam / Epic / GOG / Battle.net / Ubisoft 已安装游戏或手动添加 `.exe`，可联动加速游戏本体、启动器子进程与反作弊服务。
- **游戏长连接防断线保活**：针对联机 13–15 分钟断连问题，系统级启用 `SIO_KEEPALIVE_VALS`、45 秒半关闭收口、1 MiB 收发缓冲、UDP 10 分钟/15 分钟保活与协议级心跳（TUIC / AnyTLS / gRPC / Hysteria2）。
- **多协议订阅与批量解析**：通过 `sing-box` 支持 VLESS（Reality / Vision / XHTTP / WS）、VMess、Trojan、Hysteria1/2、TUIC v5（完整兼容 `%3A` 编码与 `insecure=1` / `allowInsecure=1`）、Shadowsocks 2022、AnyTLS、NaiveProxy、SOCKS5 等，支持订阅导入、本地文件导入与分享链接粘贴。
- **真实连接测速与 NAT 探测**：隔离测速进程逐节点验证真实连通性与延迟历史曲线，加速期间实时显示 RTT、抖动、丢包率、实时吞吐与 STUN UDP NAT 类型。

## V3.0.0 亮点

- **原生桌面架构与界面重构**：推出基于 Qt 6.8 Quick 与 Boost.Asio 的全新原生客户端（`Native/`），精简文件结构并统一程序命名（`Netch.exe`、`NetchWorker.exe`、`NetchGameScan.exe`、`NetchLatency.exe`、`NetchSubscription.exe`）及全新品牌 Logo。
- **全页面打磨与自定义安装器**：重构顶部胶囊分段导航栏与地区/协议过滤布局，修复长列表与小窗裁切；新增支持自定义安装路径与标准卸载的单文件安装向导 `NetchSetup-3.0.0-x64.exe`。
- **联机稳定性与协议解析增强**：修复 TUIC 含 `%3A` 编码凭据与证书参数解析；大幅延长 TCP/UDP/QUIC 保活阈值与并发上限，解决长时间游戏掉线问题。

完整内容见下方 [更新日志](#更新日志)。

## 工作模式

| 模式 | 说明 |
| --- | --- |
| 进程模式（`ProcessMode`） | 使用 Netfilter 驱动按进程拦截流量，适合游戏和指定应用，其他程序不受影响。 |
| TUN 模式（`TunMode`） | 使用 WinTUN 创建虚拟网卡，按路由规则接管流量。 |
| 共享模式（`ShareMode`） | 基于 WinPcap/Npcap（pcap2socks），为局域网内的主机或游戏机提供代理。 |

## 支持协议

| 协议 | 代理核心 |
| --- | --- |
| SOCKS5 | 直接使用（模式不支持认证时经 SagerNet v2ray-core 转换） |
| HTTP | SagerNet v2ray-core |
| VLESS、VMess、Trojan（TLS / REALITY） | Xray-core |
| VLESS、VMess、Trojan（无 TLS 的旧传输） | SagerNet v2ray-core |
| Shadowsocks | Xray-core 或 SagerNet v2ray-core（按加密方式选择） |
| WireGuard、Hysteria2、MASQUE | Xray-core |
| TUIC、AnyTLS、NaiveProxy | sing-box（需自行放置 `bin\sing-box.exe`） |

## 快速开始

### 方式一：安装器安装（推荐）

1. 从 [Releases](https://github.com/cbear2024/netch/releases) 下载 `NetchSetup-3.0.0-x64.exe`。
2. 运行安装程序，可手动输入或浏览选择自定义安装路径，按需勾选桌面与开始菜单快捷方式。
3. 启动 `Netch.exe`，导入订阅或粘贴节点链接，选择游戏与节点后点击“开始加速”。

### 方式二：便携压缩包

1. 从 [Releases](https://github.com/cbear2024/netch/releases) 下载 `Netch-v3.0.0-win-x64.zip` 并解压到任意目录。
2. 双击根目录快捷方式 `Netch.lnk` 或运行 `bin\Netch.exe`（需进程捕获时建议以管理员身份运行）。
3. 在“节点”页添加订阅/粘贴分享链接并测速选优，在“首页”或“加速”页一键加速。

## 游戏加速建议

- **使用“游戏合集”模式**：在模式列表中选择“游戏合集：EA + Steam + Rockstar/GTA + PUBG + CS2 + 反作弊（含子进程）”。规则按安装路径匹配，游戏装在任意磁盘或游戏库目录都能识别；局域网流量直连。
- **Steam 下载也会走代理**：该模式会代理 Steam 客户端本身。大量下载游戏前，可临时切换到只代理游戏的“Steam Games”模式。
- **每次只能启用一个模式**：需要的游戏不在合集中时，可在“模式”菜单中新建进程模式，或复制 `mode\Game` 下的规则文件自行修改。
- **进程优先级优化**：默认开启。加速期间 Netch、xray、sing-box、tun2socks、pcap2socks 以“高于正常”优先级运行，并退出电源节流。如需关闭，在 `data\settings.json` 中设置 `"GameProcessBoost": false`。
- **进程规则写法**：每条规则是一个对进程完整路径做搜索的正则表达式（ECMAScript 语法，不区分大小写），例如 `\\steamapps\\` 匹配所有 Steam 游戏库中的程序，`\\cs2\.exe$` 只匹配 `cs2.exe`。

### VLESS + WebSocket

VLESS + WebSocket 配置由 Xray-core 处理。请确保地址、端口、UUID、WebSocket 路径、Host/SNI 和 TLS 设置与服务端一致。节点、服务端和所选工作模式都必须支持 UDP，UDP 转发才能正常工作。

较新的 Xray-core 不接受部分旧配置中的 `Allow Insecure`。连接失败时，应优先使用有效证书并关闭该选项，而不是跳过证书校验。

## UDP 与 NAT 检测

NAT 检测通过当前节点的 SOCKS5 UDP 通道访问 STUN 服务器，整个检测最长 20 秒。结果含义如下：

| 结果 | 含义 |
| --- | --- |
| `1` | Endpoint-Independent Mapping，并且过滤行为适合入站打洞。 |
| `2` | 地址映射较宽松，但过滤行为更严格。 |
| `3` | Address/Port-Dependent Mapping，通常不利于 P2P 打洞。 |
| `NoUDP` | STUN Binding 请求未通过当前代理通道完成。 |
| `Timeout` | DNS、代理握手或 STUN 请求超过总超时。 |
| `UnsupportedServer` | STUN 服务器不支持完整的 RFC 5780 映射/过滤测试，不等同于节点不支持 UDP。 |

> Google 等部分公共 STUN 服务只支持基础 Binding。它们可以返回公网地址，但可能无法完成 NAT 类型分类。遇到 `UnsupportedServer` 时，请在设置中更换支持 RFC 5780 的 STUN 服务器后重试。

## 代理核心

- **Xray-core**：构建脚本下载固定版本并校验 SHA-256，用于 TLS、REALITY、Vision、XHTTP、WebSocket、WireGuard、Hysteria2 等配置。
- **SagerNet v2ray-core**（`v2ray-sn.exe`）：用于 Xray 已移除的旧传输和部分 Shadowsocks 加密方式。
- **sing-box**：用于 TUIC、AnyTLS 和 NaiveProxy。构建脚本不会打包，请将 Windows x64 版 `sing-box.exe` 放到 `bin\` 或 `bin\sing_box\` 目录。

## 从源码构建

### 环境要求

- Windows 10/11 x64
- Visual Studio 2022，并安装“使用 C++ 的桌面开发”工作负载
- .NET SDK 10（已使用 `10.0.402` 验证；应用目标框架为 `net8.0-windows`）
- PowerShell 5.1 或更高版本
- 可访问 NuGet 和构建脚本所需下载地址的网络

在普通 PowerShell 或 Developer PowerShell for Visual Studio 中执行：

```powershell
git clone https://github.com/cbear2024/netch.git
cd netch
dotnet restore .\Netch\Netch.csproj
.\build.ps1 -Configuration Release -OutputPath release
```

完整发布文件位于 `release` 目录。`build.ps1` 会构建 .NET 前端、Redirector、RouteHelper 和所需代理核心，并生成可直接运行的目录结构：

- 不在 PATH 中的 `msbuild` 会通过 `vswhere` 自动定位。
- 从压缩包解压的子脚本带有“来自网络”标记时，会被自动解除，无需修改执行策略。
- 默认每次都重新编译各组件，避免打包旧二进制。CI 从缓存恢复各组件的 `bin` 目录后使用 `-UseCache` 跳过编译：

```powershell
.\build.ps1 -Configuration Release -OutputPath release -UseCache
```

### 分组件调试构建

```powershell
dotnet build .\Netch\Netch.csproj -c Debug -p:Platform=x64
msbuild .\Redirector\Redirector.vcxproj /p:Configuration=Debug /p:Platform=x64
msbuild .\RouteHelper\RouteHelper.vcxproj /p:Configuration=Debug /p:Platform=x64
```

Debug 版 Redirector 会在控制台输出每个连接和 DNS 包的匹配日志，便于调试进程规则。

### 发布新版本

1. 在 `docs/release-notes/` 下新建 `<版本号>.md`（例如 `3.0.0.md`），用 Markdown 编写本次更新内容。
2. 推送形如 `v3.0.0` 的标签并上传打包产物（或触发发布流程）。

```powershell
git tag v3.0.0
git push origin v3.0.0
```

## 目录结构

| 目录 | 内容 |
| --- | --- |
| `Native` | 新版 V3.0.0 C++20 / Qt 6.8 Quick 客户端、Boost.Asio 网络栈、安装器与集成测试。 |
| `Netch` | 经典 .NET WinForms 界面、配置、节点管理和代理核心编排。 |
| `Redirector` | 基于 Netfilter 的 TCP/UDP 流量重定向组件。 |
| `RouteHelper` | 路由与网络辅助组件。 |
| `Other` | Xray、SagerNet 等代理核心的构建和打包脚本。 |
| `Storage` | 模式规则（`mode`，游戏规则在 `mode\Game`）、翻译、STUN 列表和运行时资源。 |

## 故障排查

- **启动失败**：确认以管理员身份运行，安全软件未阻止驱动或 `bin` 目录中的组件。
- **游戏没有被加速**：确认所选模式的规则能匹配游戏的完整路径；启动器拉起的游戏需要开启“包括子进程”。Debug 版构建可在控制台看到每个进程的匹配结果。
- **反作弊报网络错误**：确认反作弊服务（如 `BEService`、`EasyAntiCheat`、`EAAntiCheat`）也在规则内，“游戏合集”模式已包含这些服务。
- **TUN 模式网页首屏较慢**：在 AioDNS 设置中优先使用 `udp://DNS:53`；`tcp://` 和 `tls://` 仍可用于需要 TCP DNS 的网络。UDP 返回截断响应时会自动回退到 TCP。
- **TCP 可用但 UDP 失败**：检查节点、服务端和模式是否支持 UDP，并查看日志中的 SOCKS UDP 或 STUN 错误。
- **VLESS + WebSocket 无法连接**：依次核对 UUID、路径、Host/SNI、TLS 和服务端反向代理配置。
- **TUIC / AnyTLS / NaiveProxy 无法启动**：确认 `bin\sing-box.exe` 存在，并查看 `logging\sing-box.log`。
- **NAT 显示 `UnsupportedServer`**：更换支持 RFC 5780 的 STUN 服务器；这通常不是代理节点故障。
- **构建失败**：确认已安装 Visual Studio 2022 的 C++ x64 工具链与 .NET SDK；提示 `MSBuild not found` 时，在 Visual Studio Installer 中补装“使用 C++ 的桌面开发”。

## 更新日志

### V3.0.0

本版本推出全新重构的原生 C++20 / Qt 6.8 Quick 桌面客户端与独立安装器，围绕游戏联机稳定性、节点兼容性与界面体验进行了系统升级。

#### 原生客户端与界面体验
- **全新 Qt Quick 桌面工作台**：重构首页、节点管理、实时加速监测、游戏库与设置中心 5 大页面，提供深色黑曜石与极简浅色双主题切换。
- **顶部导航与筛选打磨**：重做胶囊分段式顶部导航栏，节点页采用自适应地区筛选 `Flow` 与分组/协议分层侧栏，消除窄屏裁切与重复文案；新增全新多尺寸 `.exe` 品牌 Logo。
- **统一二进制命名与目录精简**：主程序及辅助组件统一命名为 `Netch.exe`、`NetchWorker.exe`、`NetchGameScan.exe`、`NetchLatency.exe`、`NetchSubscription.exe` 与 `NetchSoui.exe`，并裁剪未使用的 Qt 主题库与调试插件。
- **单文件安装向导**：新增原生 Win32 安装器 `NetchSetup-3.0.0-x64.exe`，支持手动选择安装目录、按需 UAC 提权、桌面/开始菜单快捷方式及标准 Windows 卸载流程。

#### 协议兼容性与联机防断连
- **13–15 分钟长连接稳定性优化**：为 TCP/UDP 转发栈配置 `SIO_KEEPALIVE_VALS`、45 秒半关闭超时、`1024` 并发上限、`SIO_UDP_CONNRESET` 容错与 `1 MiB` 缓冲区；`sing-box` 配置全面启用 `udp_timeout: 15m`、`tcp_keep_alive: 1m`、TUIC/AnyTLS/gRPC 保活参数。
- **订阅与分享链接导入修复**：修复含 `%3A` URL 编码凭据的 `tuic://` 链接及 `insecure=1` / `allowInsecure=1` 参数识别，支持多种非标准分享链接容错解析与批量粘贴导入。
- **环境诊断与辅助进程自检**：`AppController` 统一辅助组件路径解析与缺失错误提示，环境体检完整覆盖所有原生辅助组件与 `sing-box` 核心。

### 2.0.1

本版本围绕游戏加速的延迟、稳定性和资源占用做了一轮全面优化，并修复了若干缺陷。

#### 网络转发（Redirector）

- **代理 DNS 复用连接**：进程模式下的 DNS 查询共享一个长期存在的 SOCKS5 UDP 关联，按 DNS 事务 ID 多路复用。之前每次查询都要重新握手、创建套接字和两个线程，使用 VLESS/VMess/Trojan 等协议时还会额外建立一次 TLS 连接。连续多次无响应时会自动重建关联。（`Redirector/DNSHandler.cpp`）
- **转发线程高优先级**：TCP 接入/转发、UDP 接收、DNS 转发线程以 `THREAD_PRIORITY_HIGHEST` 运行，游戏占满 CPU 时转发不再排队。（`Redirector/Utils.cpp`）
- **UDP 缓冲区 1 MiB**：减少游戏与语音突发流量时的系统丢包。（`Redirector/SocksHelper.cpp`）
- **TCP 转发缓冲区 16 KiB**：原为 1446 字节，降低大流量时的系统调用次数，小包延迟不变。（`Redirector/TCPHandler.cpp`）
- **Release 版不再逐连接/逐包输出日志**，ICMP 模拟延迟不再阻塞驱动回调线程。（`Redirector/EventHandler.cpp`、`Redirector/IPEventHandler.cpp`）
- **进程规则不区分大小写**，与 Windows 路径行为一致。（`Redirector/Redirector.cpp`）
- **“包括子进程”沿父进程链最多追溯 6 层**：原来只检查直接父进程，启动器 → 引导程序 → 游戏的多层启动会漏掉。使用进程创建时间排除 PID 复用造成的误匹配。（`Redirector/EventHandler.cpp`）

#### 进程调度

- 加速期间将 Netch、xray、sing-box、tun2socks、pcap2socks 提升到“高于正常”优先级，并关闭 Windows 电源节流（EcoQoS）；停止后 Netch 恢复默认。可在 `data\settings.json` 中设置 `"GameProcessBoost": false` 关闭。（`Netch/Utils/ProcessTuning.cs`）
- 进程模式的流量统计改为读取 Redirector 计数，不再启动系统级内核网络追踪（ETW），降低游戏时的 CPU 占用。（`Netch/Utils/Bandwidth.cs`）

#### 游戏规则

- 新增进程模式“游戏合集”：EA App + EA 游戏、Steam + Steam 游戏、Rockstar Games + GTA 全家桶、PUBG、CS2，包含 EasyAntiCheat、BattlEye、EA AntiCheat、FACEIT 等反作弊与子进程，局域网流量直连。（`Storage/mode/Game/Game Collection (EA Steam Rockstar PUBG CS2).json`）

#### 缺陷修复与性能

- DNS 解析去掉全局锁，改为并发解析并合并相同查询，系统解析器增加超时。（`Netch/Utils/DnsUtils.cs`）
- 节点测速取三次探测中的最佳成功结果，不再因最先返回的失败结果误报。（`Netch/Models/Server.cs`）
- 修复进程模式规则校验的延迟求值问题，规则被清空后又被重新注册。（`Netch/Controllers/NFController.cs`）
- 修复快速停止/启动时 NAT 与 HTTP 检测互相释放取消令牌的竞争；NAT 检测增加 20 秒总超时，HTTP 检测遵循“请求超时”设置，界面不再停留在“Testing”。（`Netch/Forms/MainForm.cs`、`Netch/Utils/Socks5ServerTestUtils.cs`、`Netch/Controllers/MainController.cs`）
- 修复单节点测速未等待结果、启动后测速间隔为 0 时的死循环、每秒整窗重绘、通过代理更新订阅失败后代理未停止。（`Netch/Forms/MainForm.cs`）
- 代理核心启动改为事件驱动，核心提前退出时立即报错，不再等满 50 秒。（`Netch/Controllers/Guard.cs`）
- GeoIP 数据库只加载一次，`Ping` 对象正确释放；防火墙规则每次运行只检查一次；TUN 模式并行解析、更快检测虚拟网卡。（`Netch/Utils/Utils.cs`、`Netch/Utils/Firewall.cs`、`Netch/Controllers/TUNController.cs`）
- 移除已不再使用的 SSH、ShadowsocksR、Socks5（旧版）和 Trojan 控制器实现，相关节点改由 Xray / SagerNet / sing-box 处理。
- 两个 GBK 编码的源文件转为 UTF-8；启用可空注解上下文，消除约 670 条 CS8632 警告。

#### 构建

- `build.ps1` 出错即停止；本地默认总是重新编译，CI 使用 `-UseCache`；GeoIP 下载失败时回退到本地文件；自动通过 vswhere 定位 MSBuild，普通 PowerShell 也能构建；自动解除子脚本的网络下载标记。
- CI 更新到当前版本的 Actions，显式安装 .NET SDK，移除未使用的 Rust 步骤，收紧权限。

### 2.0.0 及更早

- 为游戏 TCP 连接启用 `TCP_NODELAY`，减少小包交互延迟。
- UDP 转发采用散布/聚集发送，减少每包复制与临时内存分配。
- 支持最大合法 UDP 数据报，并容错处理 Windows UDP reset 与异常数据报。
- SOCKS 和 STUN 地址并行解析。
- UDP NAT 检测使用明确的单步超时，支持取消、IPv4 优先和 IPv6 回退。
- 停止代理或检测失败时能够可靠回收资源。
- 引入官方 Xray-core 处理现代代理配置，修复 Redirector 的 TCP/UDP 内存安全与 Windows 11 停止卡死问题。

## 上游与社区

- 上游项目：[NetchX/Netch](https://github.com/NetchX/Netch)
- 相关分支：[BoyceLig/Netch](https://github.com/BoyceLig/Netch)
- Telegram：[频道](https://t.me/netch_channel) · [群组](https://t.me/netch_group)

## 许可证

本项目基于 [GNU General Public License v3.0](LICENSE) 发布。第三方组件适用其各自许可证。
