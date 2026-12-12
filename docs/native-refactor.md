# Netch 原生客户端渐进重构方案

审查日期：2026-12-07。实施目录为 `Native/`；既有工作区中的 WinForms/WPF 修改予以保留。本阶段不把未完成的模块、协议或真实游戏测试宣称为已通过。

## 现有源码审查

| 现有模块 | 审查发现 | 迁移处理 |
| --- | --- | --- |
| `Netch/Controllers/MainController.cs` | C# 串行启动模式与代理核心；停止并行关闭两者；与窗体状态直接耦合 | 抽离业务状态机，建立独立 worker；后续用事务按逆序回滚流量接管、路由、核心 |
| `Netch/Servers/V2ray/V2rayController.cs` | 先定位 Xray / v2ray-sn，再委托 TUIC / AnyTLS / Naive；外部核心选择与协议实现混杂 | 按显式协议能力选择适配器；缺失核心不能影响无关适配器；保留旧核心作为兼容后备 |
| `Netch/Servers/Singbox/SingboxController.cs` | 本地 mixed inbound；启动后固定等待 250 ms 检查进程；不能证明 UDP 可用 | 新 worker 先运行实际 `check`，再执行 SOCKS5 方法协商和 UDP Associate；不读取日志关键词判断就绪 |
| `Netch/Controllers/Guard.cs` | 已有超时和提前退出处理；日志/临时配置依赖全局目录 | 每次 worker 使用独立临时配置；IPC 不传凭据和逐包日志；Windows Job 限制子进程生命周期 |
| `Redirector/Redirector.cpp` | 已有可复用 `aio_dial/init/free/getUP/getDL` ABI；配置是全局状态；部分初始化失败没有完整对称清理 | 保留 ABI；先做事务式封装和版本探测；不能在部分 init 失败后假设 `free` 一定安全 |
| `Redirector/EventHandler.cpp` | 已实现进程/父链规则、绕过自身、双栈；`udpSend` 持 `sendLock` 调用同步 `Associate/CreateUDP/Send` | **不符合新回调非阻塞要求**。接入新数据面之前，改为复制包及 `NF_UDP_OPTIONS` 后有界准入，网络 executor 完成握手/发送，再正确注入 |
| `Redirector/SocksHelper.cpp` | 同步 Winsock 握手、4 秒超时、每关联控制/接收线程，重连冷却；SOCKS 封装不能提供完整 IP 语义 | 迁移为异步关联对象；TCP 控制连接、UDP socket、定时器共享 strand；支持取消和 drain，避免每会话线程 |
| `Redirector/DNSHandler.cpp` | 共享 DNS UDP 关联减少握手，但仍有 detached 线程和独立生命周期 | DNS 查询合并/事务 ID 需保留；迁到受控 executor，清理必须先停止入口再排空回调 |
| `Redirector/TCPHandler.cpp` | 同步转发和 detached 线程；全局监听/连接集合 | 保留行为测试后再换异步 TCP；不与 UDP 首阶段合并重写 |
| `Redirector/IPEventHandler.cpp` | 交换源/目的地址直接生成 ICMP Echo Reply，按配置延迟返回 | **不能作为真实延迟数据**。新 UI 不接入模拟 ICMP；真实 RTT 必须标明 ICMP/TCP/STUN/游戏探测方法、目标、时间和失效状态 |
| `Netch/Controllers/TUNController.cs` | 已有 A/AAAA 节点绕过路由、IPv6、已创建路由追踪和回滚 | 保留绕过与回滚逻辑语义；独立 IP Tunnel 适配器，不让三层协议固定依赖 tun2socks |
| `RouteHelper/RouteHelper.cpp` | 使用 IP Helper 管理 IP/路由；已有原生组件 | 复用、封装、增补事务测试；不重写驱动 |
| `Storage/mode`、现有解析器/Tests | 有大量游戏规则、订阅与配置兼容逻辑，现有版本还包含 HTTP/Naive/共享模式 | 建立只读迁移和差异报告；在新功能达到一致性前保留经典版入口，禁止覆盖旧配置 |

上表记录首次静态审查的原始状态。阶段 02 已迁移有效构建中的同步 UDP/DNS/TCP 转发、分离线程与模拟 ICMP 路径，加入生命周期回滚，详见 [阶段 02 实施记录](native-phase2.md)。旧文件保留作对照；新 Qt worker 仍未加载实际驱动，不将回环/替身测试当作实机验收。

2026-12-08 补充：已实现 Qt 版机场订阅抓取、主流格式解析、多分组 / 多节点管理及选择持久化，详见 [订阅实施与验证](native-subscriptions.md)。阶段 03 的规则迁移、STUN/NAT/RTT 与恢复仍待完成。

同日补充：固定游戏测试卡片已改为本机游戏库，支持自动扫描 Steam / Epic / 常见 Windows 安装记录及手动 `.exe` 添加，详见 [游戏库实施与验证](native-games.md)。游戏发现与主程序绑定不代表流量接管已启用。

同日补充：节点单个 / 批量真实 HTTP(S) 连接测试已接入，计时不再局限于本地核心就绪；详见 [测量边界与验证](native-latency.md)。游戏 RTT、STUN/NAT 和远端 UDP 能力探测仍未实现。

## 模块与进程边界

```mermaid
flowchart LR
    UI[Qt Quick UI 无管理员权限] -->|有界状态与命令 IPC| S[业务 supervisor]
    S --> W[隔离核心 worker]
    W --> SB[sing-box 配置与进程适配]
    W --> EX[独立核心适配 待实现]
    S --> CP[流量接管 worker 待迁移]
    CP --> R[保留 Netch Redirector ABI]
    CP --> WF[WFP 适配 后续]
    R --> Q[有界入口 + 缓冲池]
    Q --> IO[Asio strand / Windows IOCP]
    IO --> D[DatagramTransport]
    IO --> T[StreamTransport]
    IO --> IP[IP Tunnel]
    IP --> WT[Wintun / 独立三层核心]
```

当前代码：UI/supervisor 在一个非提权进程；worker/core 各自独立进程；纯逻辑与原生 UDP 模块和 Qt 分离。图中接管 worker、WFP/Wintun 和原生流量桥仍待实施。当前原生 UDP 只有回环测试使用，没有偷偷接管系统流量。

适配器需要声明 Stream、Datagram、IP Tunnel，另需运行时能力（认证、IPv6、域名、最大数据报、源端口要求、链式拨号、MTU、分片、恢复策略）。声明只用于选择；必须先完成二进制版本和配置检查，再做端到端能力探测。配置校验不能代替真实数据面测试。

## 协议迁移矩阵

| 协议 | 阶段 01 状态 | 后续路径 |
| --- | --- | --- |
| Direct TCP / UDP | sing-box direct 单节点校验；原生异步 UDP 独立模块已实现，原生 TCP 未实现 | 原生 Stream + Datagram |
| SOCKS5 UDP Associate | sing-box outbound 配置；核心 inbound 关联握手；RFC 1928 数据报编解码 | 原生异步关联/认证/控制断线恢复 |
| TUIC v5、Hysteria 1/2 | sing-box outbound 单节点配置；由实际核心 check | 先端到端兼容，再选择原生 QUIC 适配 |
| Shadowsocks / 2022 | sing-box outbound，2022 方法校验 | 原生加密/重放保护和向量测试 |
| VLESS / Reality / XUDP、VMess、Trojan、AnyTLS | sing-box outbound；Reality/XUDP 字段原样留给核心校验 | 与 Xray 兼容性回归后再迁移原生实现 |
| ShadowsocksR | 注册为待实现；拒绝启动 | 独立可信核心适配与版本/许可证审核 |
| WireGuard | 注册为待实现；IP Tunnel 接口保留 | 独立 WireGuard 三层适配；不强制绕过 SOCKS |
| OpenVPN | 注册为待实现 | 独立 OpenVPN 进程与 management 接口、路由事务 |
| KCP | 注册为待实现 | 独立核心；定义具体封装/认证/FEC，不能把 KCP 名称当成可互通协议 |
| MASQUE | 注册为待实现 | 区分 CONNECT-UDP 与 CONNECT-IP，能力协商后选择 Datagram 或 IP Tunnel |
| 旧 HTTP、NaiveProxy | 保留目录记录，不允许作为游戏 UDP 节点导入 | 经典版继续提供原功能，后续按真实 UDP 能力决定迁移 |

参考实际的 [sing-box outbound 文档](https://sing-box.sagernet.org/configuration/outbound/)、[endpoint 文档](https://sing-box.sagernet.org/configuration/endpoint/)、[VLESS/XUDP 文档](https://sing-box.sagernet.org/configuration/outbound/vless/)。在线文档可能描述新版本；**程序实际运行的版本、构建标签和 `check` 结果才是准入依据**。Qt 构建遵循 [Qt QML CMake 文档](https://doc.qt.io/qt-6/qt-add-qml-module.html)。

## UDP 数据面约束

1. 接管层按进程/endpoint 选择策略，数据面不解析/限制游戏负载；STUN、TURN、QUIC、DTLS、RakNet 及私有协议都视为不透明字节。标准 UDP 单播的数据报边界、地址族、空包都必须保留。
2. 入口持有驱动内存的时间必须有限；复制必要的目标/选项/包后 `tryPush`。队列/缓冲池耗尽明确计数丢包，不阻塞、不无限排队、不悄悄直连。资源释放在 executor 执行。
3. 会话以驱动 endpoint + 本次运行 generation + 本地地址/端口标识，不能只以 PID 或目标地址标识；同一本地会话多个目标共享端口映射。当前 `SessionTable` 是 executor 内的基础结构，尚未连接驱动。
4. 本地源端口保持与远端 NAT 端口保持分开：SOCKS/多级中继和服务端 NAT 可能改变公网端口，客户端不能承诺远端保端口或任意 NAT 下 P2P 成功。
5. 当前 MTU 策略仅计算预算/拒绝超限。IP 分片、SOCKS FRAG、协议自身分片是三种不同机制；当前 codec 明确拒绝 SOCKS FRAG≠0，未实现重组。后续重组必须有每会话字节上限、包数上限、超时、防重放和乱序测试，不能声称已支持完整分片。
6. 心跳不得向未知游戏端点注入私有包；只在隧道协议控制通道发送协商支持的 keepalive。UDP 不自动重传游戏负载；重连后的 generation 与旧控制/收包回调隔离。
7. 路由先固化物理出口和所有中继 A/AAAA 绕过，再启用接管；每个变更记录原状态并逆序回滚。连接图必须无环，核心进程/路径与本地控制端口明确绕过；多级中继逐跳核验 MTU 和数据面能力。
8. 拥塞控制属于实际传输协议；FEC 只能是双方明确支持的可选模块。不能对任意 UDP 在客户端单方面添加 FEC，也不能把 QUIC 的可靠流当成无队头阻塞的数据报。

## 迁移阶段与出口条件

| 阶段 | 工作 | 出口条件 |
| --- | --- | --- |
| 01（已落地） | 源码审查、Qt 工作台、协议目录、核心 worker、原生 UDP 基础 | 本地构建/回环/核心生命周期通过，见验证记录 |
| 02（实现及本地验证完成，实机待验） | 保留 ABI，迁移 UDP/DNS/TCP 为有界异步转发；初始化回滚与回调排空 | 本地回环/受控故障/替身验证通过；真实驱动、长时与游戏验收仍待执行 |
| 03 | 配置/订阅/规则只读导入，多节点管理，真实 STUN/NAT/RTT、故障恢复 | 与旧客户端功能对照通过，未知/过期结果正确展示，UI 无模拟指标 |
| 04 | 独立 Wintun / IP Tunnel、WireGuard/OpenVPN/MASQUE，路由事务及防循环 | 双栈/网络切换/崩溃恢复与路由回滚实测通过 |
| 05 | 独立 SSR/KCP 核心，后续逐一替换原生协议模块，按需 OpenSSL/MsQuic | 互操作测试、协议向量、压力/故障注入、第三方许可与包校验通过 |
| 06 | BF1/GTA V/PUBG/CS2 专项与发布 | 真实账号/服务器/网络环境验收，基线资源/时延报告，完整安装与卸载回滚 |

当前未给出虚构的 CPU/内存/RTT 降幅或生产可用保证。先在同一主机/网络/流量回放上记录旧版基线，再设定与验证预算；预算不能替代实测证据。
