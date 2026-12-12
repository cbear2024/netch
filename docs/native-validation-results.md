# 阶段 01 本地验证记录

日期：2026-12-07。范围为本次新增的 `Native/`；原客户端和用户已有修改没有参与本次重构构建，也没有被改写。

本文件保留阶段 01 的验证快照。后续阶段 02 已修改 Redirector 用户态代码和 C# interop，最新实现、测试及未完成事项见 [阶段 02 记录](native-phase2.md)。

## 环境与产物

- Windows x64，MinGW 13.1.0，Qt 6.8.3，Boost 1.87.0，CMake 4.5.1，Ninja 1.13.2。
- 桌面/worker/测试构建输出：`Native/out/desktop-qt/`。
- 带 Qt 运行库的安装目录：`Native/out/package-ready/`，启动文件 `bin/netch_desktop.exe`。不包含 sing-box；在设置中选择受信任核心。
- sing-box 1.14.8 官方 Windows amd64 压缩包 SHA-256：`2d92eebbfe43cba7830eabac506309a97bf7ba6b2e8ba54543dc49baf3fb84f6`，与 GitHub release 资产 digest 比对后解压。
- 实际测试核心可执行文件 SHA-256：`3d017d140f8036abbadb1d66da82511a79db26312e46b2df03f19ec89f5cec1f`。

这些是本地测试产物路径，不进入源码版本控制。新增 CI 仅运行跨平台基础测试，尚未在远端 CI 执行。

## 已通过

| 检查 | 观测结果 |
| --- | --- |
| C++20 / Qt 完整构建 | `netch_desktop`、`netch_worker`、`netch_io` 与三个测试目标编译成功 |
| `native_core` | 协议能力、双栈/域名/空包、截断与非法封装、25,000 随机输入、缓冲池、20,000 次并发队列转移、代际/过期/MTU 检查通过 |
| `native_udp_loopback` | 真实 IPv4/IPv6 不透明与空数据报回环；有界准入、源端口、停止排空、端口重绑通过；丢弃最后一个公共句柄会取消接收并释放 socket |
| `native_profiles` | 支持配置构造与不支持/不安全配置拒绝通过；这是应用配置验证，不代表每个协议服务端互通 |
| QML | `netch_desktop_qmllint` 完成，最终没有 QML 警告；五个页面及深色设置页实际渲染，人工检查截图 |
| 真实核心中继 | 使用 direct outbound，经真实 SOCKS5 认证、TCP CONNECT、UDP Associate 完成 TCP/UDP 双向回环，覆盖 IPv4/IPv6、0/2/4096 字节 UDP 数据报 |
| 生命周期 | 开发目录 10 次完整启停、安装目录另 3 次完整启停；正常退出后临时配置和已知核心子进程回收 |
| 故障 | 核心被终止、父控制管道 EOF、worker 被终止后，测试创建并持有身份的核心子进程已退出 |
| 启动准入 | 被占用端口被拒绝，没有终止端口所有者；应用接受但真实 sing-box schema 拒绝的配置不会进入 ready |
| 独立安装目录 | 将 PATH 缩减为 Windows 系统目录，安装目录 worker 中继/生命周期及五页面渲染仍通过；不依赖 Qt SDK 或编译器 PATH |
| 源码格式 | 本次新增源文件检查没有行尾空白；整个仓库的 `git diff --check` 会报告用户先前修改中的行尾空白，本次没有更改这些文件 |

Qt 离屏平台需要 Windows TTC 字体显式加载；截图入口已处理微软雅黑字体集合，测试包额外部署 offscreen 平台插件。常规 Windows 运行使用 native Windows 平台。

## 未执行或尚未实现

没有远端 TUIC/Hysteria/SS/SS2022/VLESS/VMess/Trojan/AnyTLS 测试节点，因此这些协议当前只完成通用配置适配，未宣称互操作验证通过。新客户端尚未加载 Redirector、接管游戏流量或修改系统路由；WireGuard/OpenVPN/SSR/KCP/MASQUE 的运行适配、IP 分片重组、FEC、NAT/P2P、网络切换与性能基线仍待实施。

Battlefield 1、GTA V、PUBG、CS2 的 24 小时在线、P2P、抖动/丢包和切换测试均未执行。回环或单元测试不能替代这些验收。完整操作与记录要求见 [专项测试计划](native-validation.md)。
