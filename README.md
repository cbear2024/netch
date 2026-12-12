<p align="center">
  <img src="Native/src/app/netch.svg" width="96" alt="Netch logo" />
</p>

<h1 align="center">Netch V3.0.0</h1>

<p align="center">
  <strong>Windows x64 原生 C++20 / Qt 6.8 游戏与全场景低延迟加速工作台</strong><br />
  <sub>Native C++ / Qt Quick &amp; Boost.Asio Game Accelerator · Engineered for Low-Latency UDP Relay</sub>
</p>

<p align="center">
  <a href="https://github.com/cbear2024/netch/releases/tag/v3.0.0"><img src="https://img.shields.io/github/v/release/cbear2024/netch?style=flat-square&color=0EA5E9" alt="Release" /></a>
  <img src="https://img.shields.io/badge/version-V3.0.0-10B981?style=flat-square" alt="Version V3.0.0" />
  <a href="https://github.com/cbear2024/netch/actions/workflows/native.yml"><img src="https://github.com/cbear2024/netch/actions/workflows/native.yml/badge.svg?branch=main" alt="Native CI" /></a>
  <img src="https://img.shields.io/badge/platform-Windows%20x64-2563EB?style=flat-square" alt="Windows x64" />
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPLv3-64748B?style=flat-square" alt="GPLv3" /></a>
</p>

> [!IMPORTANT]
> 本项目为 Netch 社区维护分支（[cbear2024/netch](https://github.com/cbear2024/netch)），**非 NetchX 官方发行版**。使用进程拦截与系统路由模式时需以管理员权限加载 `netfilter2` 驱动。

---

## 📦 下载与快速开始

前往 [GitHub Releases v3.0.0](https://github.com/cbear2024/netch/releases/tag/v3.0.0) 选择任意版本：

| 发行形式 | 文件名 | 适用场景 |
| --- | --- | --- |
| **安装版（推荐）** | `NetchSetup-3.0.0-x64.exe` | 支持**手动选择安装路径**、按需 UAC 提权、桌面/开始菜单快捷方式与标准卸载 |
| **便携版** | `Netch-v3.0.0-win-x64.zip` | 解压即用，双击根目录 `Netch.lnk` 或 `bin\Netch.exe` 启动（已内置 `sing-box.exe`） |

1. 运行 `Netch.exe`（需要进程接管时右键“以管理员身份运行”）。
2. 在 **节点** 页点击 `+ 订阅`、`粘贴节点` 或 `导入文件`，完成后点击 `全员测速` / `一键选优`。
3. 在 **首页** 或 **游戏库** 选择游戏（自动扫描 Steam / Epic / GOG / Battle.net / Ubisoft 或手动添加 `.exe`），点击 **开始加速**。

---

## ✨ V3.0.0 核心特性

- **原生 C++ / Qt 6.8 五大工作区**：重构 **首页 / 节点 / 加速 / 游戏库 / 设置**，支持深色黑曜石与极简浅色双主题、高 DPI 适配与独立进程隔离架构（`Netch.exe`、`NetchWorker.exe`、`NetchGameScan.exe`、`NetchLatency.exe`、`NetchSubscription.exe`）。
- **游戏 + 平台联合加速**：支持**仅游戏进程**与**游戏 + 平台联合**两种模式，规则自动匹配多盘符安装目录并覆盖启动器子进程及反作弊服务（EAC / BattlEye / FACEIT 等）。
- **联机长连接防断线保活**：针对 13–15 分钟掉线问题，转发栈启用 `SIO_KEEPALIVE_VALS`、45 秒半关闭收口、`1024` 并发上限、`SIO_UDP_CONNRESET` 容错与 `1 MiB` 收发缓冲；`sing-box` 启用 `udp_timeout: 15m`、`tcp_keep_alive: 1m` 与协议心跳。
- **真实测速与实时监测**：基于隔离进程验证节点真实 HTTP/代理连通性并绘制延迟曲线；加速期间实时展示 RTT、抖动、UDP 丢包率、上传/下载速率及 **STUN UDP NAT 类型**。
- **开箱环境自检**：设置中心一键诊断 `sing-box.exe`、全部原生组件、`Redirector.bin` / `nfapi.dll` 与 `netfilter2` 驱动状态。

---

## 🌐 支持协议与传输

全部原生客户端节点统一由隔离工作进程驱动 `sing-box` 与 `Redirector` 转发：

| 协议 | 支持传输 / 安全特性 | 游戏推荐特性 |
| --- | --- | --- |
| **TUIC v5** | QUIC / TLS / BBR、`%3A` 编码凭据、`insecure=1` / `allowInsecure=1` | 默认 BBR + 10s 心跳 + 原生 UDP 多路复用 |
| **Hysteria 1 / 2** | QUIC、端口跳跃、Brutal 拥塞控制、Salamander 混淆 | 弱网抗丢包、自动带宽与分片适配 |
| **VLESS** | TCP / Reality / Vision / XHTTP / WebSocket / gRPC | Vision 穿透 + XUDP 锥形 NAT 映射 |
| **Trojan / VMess** | TLS / uTLS Chrome 指纹 / WS 0-RTT / AEAD | 多路复用保活与 UDP 分片优化 |
| **Shadowsocks / 2022** | AEAD / AEAD-2022 抗重放、UoT | 轻量 UDP Over TCP 转发 |
| **AnyTLS / Naive / SOCKS5** | TLS 会话复用 / HTTP2 / 标准 SOCKS5 UDP | 直连兜底与兼容过渡节点 |

---

## 🎮 常见排错要点

- **NAT 检测显示 `UnsupportedServer`**：部分公共 STUN（如 Google）仅支持基础 Binding，不支持完整 RFC 5780 映射过滤测试，可在 **设置 → 网络与测速设置** 更换 STUN 服务器。
- **反作弊报网络异常 / 游戏未接管**：确认所选规则覆盖游戏与反作弊服务路径（如“游戏合集”模式），并在加速前开启 **同时加速游戏平台**。
- **下载游戏走代理耗流量**：在左下角或加速页切换为仅加速游戏本体规则，避免 Steam/Epic 下载走节点带宽。

---

## 🛠️ 源码构建与目录结构

| 目录 | 说明 |
| --- | --- |
| `Native/` | V3.0.0 C++20 / Qt 6.8 Quick 客户端、Boost.Asio 网络转发、安装器与集成测试 |
| `Redirector/` | 基于 Netfilter (`nfapi`) 的 Windows TCP/UDP 进程拦截组件 |
| `Storage/` | 游戏与全局分流规则（`mode/`、`mode/Game/`）及运行时资源 |
| `Netch/` / `RouteHelper/` | 经典 .NET WinForms 客户端与路由辅助组件 |

```powershell
# 构建原生 V3.0.0 客户端（需 Windows x64 + CMake ≥ 3.24 + Qt ≥ 6.8 + Ninja）
cd Native
cmake --preset desktop -DCMAKE_PREFIX_PATH="<Qt_6.8_PATH>"
cmake --build out/desktop --parallel
ctest --test-dir out/desktop --output-on-failure

# 打包单文件安装器 NetchSetup-3.0.0-x64.exe
.\build-installer.ps1
```

<details>
<summary>历史版本更新记录（V3.0.0 / 2.0.1）</summary>

- **V3.0.0**：全面推出原生 C++20 / Qt 6.8 客户端与单文件安装器 `NetchSetup-3.0.0-x64.exe`；重构 5 大工作区与顶部胶囊导航；修复 TUIC `%3A` 凭据解析与 15 分钟游戏断连保活；详见 [3.0.0 Release Notes](docs/release-notes/3.0.0.md)。
- **2.0.1**：代理 DNS 复用连接、转发线程高优先级、1 MiB UDP 缓冲区、新增“游戏合集”模式；详见 [2.0.1 Release Notes](docs/release-notes/2.0.1.md)。

</details>

---

## 许可证与致谢

基于 [GNU General Public License v3.0](LICENSE) 开源发布 · 上游参考 [NetchX/Netch](https://github.com/NetchX/Netch) · [BoyceLig/Netch](https://github.com/BoyceLig/Netch)
