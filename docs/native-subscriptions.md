# Qt 原生客户端：机场订阅

2026-12-08。补齐单节点导入之后的多订阅、多节点管理，仍处于渐进迁移阶段。订阅解析成功、核心配置校验和游戏实际接管是三个独立结果。

## 使用

在「节点管理 → 添加订阅」粘贴 HTTP / HTTPS 机场地址，可填写名称及 User-Agent。留空名称时优先使用服务商 `profile-title` / `content-disposition` 标题。添加时立即抓取，之后可按订阅点击「更新」；也可导入本地 `.txt`、`.yaml`、`.yml` 或 `.json` 文件。节点支持按名称、分组或协议搜索，点选后使用底部「连接节点」。连接前仍执行真实 `sing-box check`。

服务商提供的 `subscription-userinfo` 上传、下载、总量及到期时间按原值显示；没有提供的字段不推算。它们不是本客户端实测流量。更新失败、返回空内容、错误页或没有兼容节点时，保留原分组；更新成功按分组原子替换。以规范化出口配置的 SHA-256 标识节点，因此同一端点重排或改名可保留选择。选中节点被删除时先选择同分组剩余节点。运行核心时禁止修改节点与订阅，避免当前连接与显示选择不一致。

## 格式与兼容边界

| 输入 | 本次实现 |
| --- | --- |
| 普通链接列表 / Base64 | 支持 UTF-8、URL-safe Base64、缺省填充、换行和注释 |
| 链接协议 | `ss://`（SIP002 / 旧整段 Base64）、`vmess://` JSON、`vless://`（TLS / Reality / XUDP）、`trojan://`、`anytls://`、`hysteria://`、`hysteria2://` / `hy2://`、`tuic://` v5、`socks5://` / `socks://` |
| Clash / Mihomo YAML、JSON | 提取内联 `proxies`，转换上述主流协议；支持基础 TCP、WS、gRPC、HTTP、HTTP Upgrade 载体，具体字段兼容范围见解析代码及测试 |
| sing-box JSON | 提取 `outbounds` 内可独立运行的节点；跳过 selector、urltest 等组与需要 detour 的节点 |
| 原单节点 JSON | 保留 `{name, protocol, outbound}` 导入；升级时首次将旧 `node.json` 迁移到本地分组 |

普通 Hysteria 2 链接支持默认端口 443，也可使用端口列表、范围或 `mport`。Clash 的 `ports` 和 `hop-interval` 会转换为 sing-box 配置。需要跳过 TLS 校验或包含 Hysteria 2 整张证书指纹的节点会保留在列表，并显示连接受限的原因。连接与测速会执行相同的配置检查。

SSR、WireGuard、OpenVPN、KCP、MASQUE 的独立适配器尚未接线。其他未迁移参数包含插件、xhttp 和 TUIC v4。导入会显示跳过的条目数量。更新没有可导入条目时会保留原分组。

本次只导入节点，订阅中的 listeners、规则、DNS、脚本和全局路由不进入运行配置。尚未实现远程 `proxy-providers` 展开、嵌套订阅、自动定时更新、订阅代理设置、旧 C# `data/settings.json` 订阅批量迁移；保留经典版原功能。当前抓取使用直连和系统证书校验，支持自定义 User-Agent。

## 进程、数据与限制

- `netch_subscription.exe` 是独立 Qt Core / Network 进程，异步 HTTP，抓取与 YAML 解析均不在 UI 线程。
- URL 通过 stdin 传递，不放入命令行；错误消息不含 URL、响应体或节点口令。UI 列表仅接收节点名称、协议、分组、元数据及订阅域名。
- 15 秒传输超时、25 秒抓取总时限、父进程 30 秒终止上限；最多 5 次重定向，拒绝 HTTPS 降级。没有忽略证书错误的处理器。
- 单次响应 / 本地文件 4 MiB、每节点 64 KiB、每组 512 节点、32 个分组、订阅库 32 MiB、返回 IPC 8 MiB。YAML 转换有递归深度与展开预算；解析器在子进程内，超时可终止。
- `subscriptions.json` 保存在 Qt AppLocalDataLocation，通常是 `%LOCALAPPDATA%/Netch/NetchNative/`；URL token 与节点凭据是当前用户目录中的明文配置，写入使用 `QSaveFile`。选中的 `node.json` 只在连接前生成。库损坏时保留原文件并停止写入，不覆盖经典版配置。
- YAML 使用固定 SHA-256 校验的 yaml-cpp 0.8.0，CMake 首次配置需联网；可通过 `FETCHCONTENT_SOURCE_DIR_YAML-CPP` 指定预先校验的本地源码。安装包包含其 MIT 许可证。

## 本地验证

7 组 CTest 全部通过，含原有网络基础测试，以及新增订阅解析、存储与 AppController 完整交互流程。覆盖普通 / Base64 / YAML / JSON、协议字段转换、中文 / URL 编码 / IPv6、重复节点、失败保留、重排改名、选择恢复、保存失败回滚、旧单节点迁移、删除后不重新出现及损坏库保护。

`subscription_integration.py` 在本地 HTTP 服务验证普通响应、Base64、重定向 / 循环 / 非 HTTP 目标、错误状态、错误页、大小上限、请求头、元数据和本地文件导入；验证将 HTTPS 发向普通 HTTP 服务时正常拒绝。未使用真实机场 token，未测试付费节点或远端协议握手。

10 类 URI 节点与 10 类 Clash 节点生成配置后，均通过本地官方 sing-box 1.14.8 的真实 `check`。QML lint 无警告，深浅主题及空 / 有节点界面通过离屏渲染。渲染夹具只存在临时数据目录，不进入用户真实订阅库。

```powershell
ctest --test-dir Native/out/desktop-qt --output-on-failure
py Native/tests/subscription_integration.py --worker Native/out/desktop-qt/netch_subscription.exe --core C:/Netch/bin/sing-box.exe
cmake --build Native/out/desktop-qt --target netch_desktop_qmllint
```

转换依据：[sing-box outbound](https://sing-box.sagernet.org/configuration/outbound/)、[Mihomo 代理配置](https://wiki.metacubex.one/config/proxies/)。外部核心版本仍可能改变字段支持，运行时以所选核心检查结果为准。
