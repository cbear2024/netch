# 节点真实连接延迟测试

2026-12-08。此前 Qt 客户端只验证 sing-box 本地 SOCKS5 UDP Associate 就绪，未测量远端连接。本次新增独立的 `netch_latency.exe`，可对单个节点或筛选后的节点列表执行真实 HTTP(S) 请求测试。

## 使用

在「节点管理」点击节点行右侧「测试」，或先搜索筛选再点击「测试列表」。可填写自定义测试地址，默认 `https://www.gstatic.com/generate_204`，推荐使用返回 204 的 HTTPS 地址。每批最多 512 个节点，顺序执行；「取消」停止当前请求并取消剩余队列。需要先在设置中选择可信的 sing-box 可执行文件。

成功显示实际测得的毫秒数；失败显示超时、连接失败、TLS 失败、HTTP 异常或核心失败，不生成伪造耗时。悬停可查看原因和采集时间。结果只保存在当前会话中，5 分钟后显示过期；修改测试地址会清空旧结果。批量测试不切换当前选中节点，不重启已连接的核心。

## 测量含义

每个节点启动独立 sing-box 实例，使用该节点的 outbound 和随机认证的本地 SOCKS5 监听端口。真实 `check` 与本地准备完成之后，才开始单调时钟计时：

`连接本地 SOCKS → 本地认证 → 经所选节点 CONNECT 目标 → HTTPS 时校验证书 / 主机名并完成 TLS → 发出 GET → 收到完整 HTTP/1.x 响应头`

收到 2xx 为成功；3xx 等状态明确报错，不跟随重定向。读到响应头即结束，不下载完整响应体。每次均使用新连接，没有 HTTP 缓存、Cookie 或连接池复用；目标域名通过 SOCKS CONNECT 交给核心 / 协议适配器处理，测试组件不自行解析目标域名。

该值是到测试地址的请求连接耗时，不含核心配置检查和启动时间，也不是节点服务器的 ICMP ping、游戏服务器 RTT、带宽、丢包率或远端 UDP 可达性。一个测试地址失败，也可能是目标地址或证书问题，不能据此断言所有游戏均不可达。

测试组件显式实现 SOCKS5 协商与 CONNECT，再在同一 socket 上执行 TLS / HTTP。Qt 内置代理会绕过部分回环目标，因此没有直接用其代理模式来发送测试请求；即使目标是回环地址，请求也必须经过指定核心。节点失败时没有直接请求目标的回退分支。

## 生命周期与边界

- 测试进程与正常加速 / 核心进程分离；一次只启动一个测试核心。临时配置和本地 SOCKS 凭据每次独立，目标 URL 不放入进程命令行，核心原始日志不进入 UI。
- 实际请求超时 8 秒，核心检查和准备各有 10 秒上限，UI 为整次测试设置 35 秒终止上限。取消先通过控制管道停止，2 秒后可强制回收。
- Windows Job Object 的 kill-on-close 边界和父控制管道保证测试进程退出 / 崩溃时回收它拥有的核心，不按进程名杀其他程序。正常结束清理临时配置；强杀进程时 CoreWorker 私有临时目录可能残留，需要后续统一崩溃恢复清理，不能声称强杀也执行了析构。
- 响应头最多 16 KiB，IPC 至多 64 KiB，队列最多 512 个节点，会话结果缓存有界。测试不加载驱动，不修改路由，不写入订阅库中的历史网络状态。
- 所有协议继续经过现有模块化 profile / 核心选择机制；尚未实现的独立协议适配器不会因此获得兼容能力。

## 验证记录

- 9 组 CTest 通过，包括原有网络 / 配置 / 订阅 / 游戏库回归。新增 Qt 测试覆盖真实请求计时、远端域名传递、部分响应、HTTP interim 响应、只读响应头、超时、认证失败、拒绝连接、重定向拒绝、响应限制、取消、可信 TLS、未知 CA 拒绝和主机名不匹配。
- AppController 流程使用真实 sing-box 校验单节点 / 批量结果、失败不显示数字、当前选择不变、取消剩余队列和切换地址清除旧结果。需要设置 `NETCH_TEST_CORE`，未提供时只跳过这一特定流程；本次本机验证已提供真实核心。
- `latency_integration.py` 使用官方 sing-box 1.14.8 和回环 HTTP / SOCKS 节点夹具，验证真实请求通过节点、节点拒绝时目标未收到直连回退请求、受控延迟计时、错误响应、超时、证书拒绝、取消、正常清理以及强杀后子核心回收。
- 本机也实际通过 Direct 测试 profile 请求默认公网 HTTPS 地址，收到 HTTP 204。这不是对用户机场节点、游戏延迟或所有协议互通的验收。
- QML lint 无警告，节点页离屏渲染通过；独立安装目录在不包含 Qt SDK 的 PATH 下复验。

```powershell
$env:NETCH_TEST_CORE = 'C:/Netch/bin/sing-box.exe'
ctest --test-dir Native/out/desktop-qt --output-on-failure
py -m pip install psutil
py Native/tests/latency_integration.py --worker Native/out/desktop-qt/netch_latency.exe --core $env:NETCH_TEST_CORE
# 可选公网请求：追加 --public-link
```

`tests/fixtures/latency-cert.pem` 和 `latency-key.pem` 是专门生成的非生产 TLS 测试夹具，不会加入产品安装包或系统信任库。

实现参考：[Qt SOCKS / 回环绕过说明](https://doc.qt.io/qt-6.8/qnetworkproxy.html)、[QSslSocket](https://doc.qt.io/qt-6.8/qsslsocket.html)。
