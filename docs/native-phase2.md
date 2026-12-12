# 阶段 02：原生转发与 Redirector 用户态桥接

版本 v0.2.0，2026-12-07。此阶段修改用户态转发和生命周期，保留 Netfilter SDK、内核驱动与既有进程匹配规则。实际驱动没有被加载、安装、覆盖或重启；检查时现有 `netfilter2` 服务处于运行状态。Qt 客户端仍未启用实际流量接管。

## 完成的迁移

| 模块 | 当前实现 |
| --- | --- |
| `Socks5Udp` | Asio 协程完成连接/认证/UDP Associate，监测控制连接 EOF；IPv4/IPv6 目标最多两个关联，共享一个有界发送预算和 strand；头部与池化负载散布发送，避免第二次完整负载拷贝 |
| `UdpForwarder` | 驱动无关的端点代际、包/选项复制、缓冲复用、准入/丢弃计数、空闲清理、失败冷却和注入屏障；通过可替换 Factory 创建 Datagram 适配器，默认使用兼容现有 ABI 的 SOCKS 适配 |
| `TcpForwarder` | 现有 SOCKS 兼容入口改为异步 TCP；IPv4/IPv6 分别仅监听回环、连接/路由有界、保留 FIN 半关闭、完成实际写入后计数 |
| `AsyncResolver` | 数字地址直接使用；Windows 域名通过 `GetAddrInfoExW`、事件和 `GetAddrInfoExCancel` 处理，等待完成事件后释放解析状态；不在停止时加入阻塞的 `getaddrinfo` 工作线程 |
| Redirector 回调 | `udpCreated` 只分类/登记；`udpSend` 复制并准入；握手、DNS、收发移入 executor；`udpClosed` 关闭代际屏障；过载与代理不可用时不把选中流量直接发出 |
| DNS | 复用关联/直连 socket，通过不同 wire ID 合并并发查询；核对 DNS 来源，恢复原 ID/目标/选项；超时清理，连续超时后回收关联。只有结构有效的 DNS query 才改写；游戏私有 UDP/53 数据保持不透明 |
| 生命周期 | 启动/停止序列化、活动配置拒绝修改、初始化和规则失败回滚、重复停止幂等；先停入口/注入并排空网络，再 `nf_free`，最后释放对象/进程缓存/Winsock |
| 兼容与构建 | 原有 `aio_*` ABI 和枚举编号保留；新增 `aio_getAbiVersion`（`0x00020000`）和 `aio_getUdpDropped`；修正 C# `aio_free` 的 void 声明。MSBuild/CMake 都纳入新源文件，CI 缓存包含 Native 源码 |

旧 `SocksHelper.cpp` / `DNSHandler.cpp` 已退出有效构建，保留源码用于差异审查。旧模拟 ICMP Echo Reply 被删除：IP hook 传递真实包，不制造时延。`icmpDelay` 参数仅为 ABI 兼容保留，不能再用于生成测试结果。

## 资源与并发边界

- 每个 UDP forwarder 一个 IOCP 执行线程；默认 4,096 个端点、256 个活跃 Datagram 适配器、128 个待处理包、512 个 DNS 查询。每包负载最多 65,507 字节，驱动选项最多 4,105 字节；SOCKS 封装的实际上限更小。
- 每个 SOCKS 适配器最多两个地址族关联；每个关联有 TCP 控制 socket 和 UDP socket，整个适配器共享 16 包/1 MiB 的发送预算。两族关联共用 strand；同族多目标复用关联，保留其映射端口。
- 128 个入口包预留约 8 MiB 负载空间，另外有选项空间。关联的接收缓存与内核 socket 缓存按实际活跃关联分配；这些上限不能等同于整个客户端的实测工作集。
- TCP forwarder 一个执行线程，默认最多 256 个活跃转发、4,096 个路由；两个方向分别使用 16 KiB 缓冲。进程名称/父链缓存增加 4,096 项上限并释放被淘汰的进程句柄。
- 数据准入使用 try-lock，竞争或耗尽明确计数丢弃；端点登记/关闭及注入屏障使用短互斥区，锁内没有网络握手/收发。实现不是完全无锁队列。
- 停止和端点复用与注入互斥；过期代际/旧连接回调被拒绝。停止会取消 socket、定时器、解析，执行器排空后才返回；Sink 不能从其回调内重入停止/关闭接口。

当前实现没有承诺远端公网端口保持、任意 NAT 穿透成功，或在 UDP 黑洞但 TCP 控制仍存活时自动发现所有路径故障。真实 STUN/NAT/探测与网络切换是后续阶段。

## 已执行验证

环境：Windows x64 / MinGW 13.1.0 / Boost 1.87.0 / Qt 6.8.3。沿用阶段 01 的已校验 sing-box 1.14.8 二进制；SHA-256 见 [验证记录](native-validation-results.md)。

| 检查 | 结果 |
| --- | --- |
| CMake 全量构建 | 新 `Redirector.bin`、原生网络模块、Qt 客户端/worker 与测试程序构建成功 |
| C# interop 构建 | `dotnet build Netch/Netch.csproj --no-restore -c Debug -p:Platform=x64` 通过，0 错误；现有 C# 文件产生 42 条分析器警告，本轮没有消除这些警告 |
| 五组 CTest | core、直接 UDP 回环、forwarder、原始 Redirector 生命周期（静态 API 替身）、Qt profile 通过 |
| 初始化/停止 | 40 次交替正常启动、SDK init 失败、规则失败回滚；重复停止；握手已经连接但无响应时取消；句柄数量没有持续增长 |
| 原始驱动回调链 | `udpCreated/udpSend → 原生 IOCP → 真实 sing-box → nf_udpPostReceive 替身` 通过；原包/可变长 NF 选项被调用方改写后，实际传输仍保留拷贝；DNS 和 UP/DL 字节数核对通过 |
| 真实核心 | SOCKS 认证/无认证、双栈、空包、2/4,096/12,000 字节；共享代理 DNS/直连 DNS；TCP CONNECT、双栈监听、迟到 route close、FIN 半关闭通过 |
| 受控代理故障 | 分段握手、域名 relay、保留字段/FRAG/截断/无关来源 UDP、慢握手、错误版本、认证失败、拒绝 UDP、端口 0、控制连接 EOF 均验证相应接收/拒绝/取消行为 |
| 通用适配器/生命周期 | Factory 替换、源会话标识、端点复用拒绝迟到数据、包/端点上限、失败冷却、DNS ID/来源/原目标/选项恢复、停止屏障通过 |
| Qt 与安装包 | QML 静态检查通过；v0.2.0 包含新版 Redirector 和未修改的 nfapi.dll；无 Qt SDK PATH 的安装目录页面渲染通过 |

这些回环/替身验证没有安装驱动，也不能代替真实 SDK/驱动、WFP、反作弊、P2P/NAT 和四款游戏实机验收。MSBuild 项目与 PowerShell 脚本已更新并做结构/语法检查；本机没有完整 MSVC 工具链，本轮实际编译使用 CMake/MinGW。新增 Windows MSVC 网络 CI 工作尚未在远端运行。

## 实测发现的外部核心边界

1. sing-box 1.14.8 的一个 UDP 关联先访问 IPv4 再访问 IPv6，实测关闭了控制连接。兼容适配器现按目标地址族分别建立关联，共享整体资源预算，真实双栈测试已通过。
2. 65,400 字节 UDP 经该官方核心没有完成回环。相同原生代码在受控 SOCKS relay 上通过该尺寸；真实核心正向验证限于明确列出的尺寸。测试脚本单独记录此探测，没有把它当作“任意 UDP 最大包已经支持”。
3. SOCKS 本身还有封装预算；当前拒绝非零 FRAG，不实现 SOCKS 分片重组。IP 分片、SOCKS FRAG、TUIC/Hysteria 自身分片/FEC 是不同机制，仍需分别实现和测试。

不能通过随意拆分游戏数据报来规避核心限制。后续需要协议能力/MTU 协商、适配核心版本与必要的 IP Tunnel 路径，保持游戏原始数据报边界。

## 下一阶段入口

准备可提权的独立驱动 worker、检查活动会话/驱动状态、版本与 ABI 兼容、进程规则迁移、真实统计和崩溃回滚，再接入 Qt 的启动操作。核心与辅助进程应按实际 PID/进程身份加入绕过，不能假设用户选择的核心位于应用目录，避免路由循环。现有服务正在运行时，需要明确区分“服务常驻”和“其他客户端正持有会话”，避免接管冲突。完成真实驱动验收后，再执行 [游戏专项测试](native-validation.md)。
