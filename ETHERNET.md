# 探索者 F407 V3.5 · 有线直连

当前应用使用 lwIP 2.2.1 和板载 RMII 网口。ESP8266 驱动保留作历史参考，未加入编译。请保持 PA2 与外部串口模块断开。板载 PHY 的型号由硬件批次决定，固件自动探测 MDIO 地址，使用标准协商寄存器。

## 现场使用

1. 给板子供电，用网线直连电脑，等有线网卡取得地址。运行 `Get-NetIPAddress -AddressFamily IPv4` 核对有线地址和 WLAN 地址。用 `ping 169.254.29.48` 测试板子。Ping 与电脑上的 HTTP 程序相互独立。
2. 在仓库根目录运行 `py -3 tools/direct_lan.py`，保持窗口运行。若两端口已在监听，则先确认现有服务，无需重复启动。此程序只需要 Python 标准库。
3. 打开 [采样 JSON](http://192.168.31.109:8080/samples) 并刷新，查看最新的 boot、seq、ms 和 mask。记录保存在 `build/lan-samples.sqlite`。正常约 10 秒上报一次。AGS10 预热约 120 秒，其他传感器正常时 mask 会从 7 变为 15。
4. 串口使用 USB_UART，115200 8N1，行尾 LF。发送 `eth` 查看 IP、PHY ID、协商速率、收发计数与最近 HTTP 状态。发送 `sync` 查看 net，1 等待链路，2 有链路，3 上报成功或 MQTT 已订阅，4 正在重试。发送 `sensor` 核对数据。也可从屏幕“设置 → LAN / MQTT”查看 IP。

| 角色 | 当前地址 | 用途 |
|---|---|---|
| 开发板 | 169.254.29.48/16 | 静态 IPv4，无网关 |
| 电脑有线口 | 169.254.29.47:8080 | 接受板子的 POST /samples 并转发 |
| 本机 WLAN | 192.168.31.109:8080 | 实验服务入库，GET /samples 查看数据 |

电脑的有线地址由 Windows 自动配置，重连后可能变化。板子只用网线，电脑上两个地址之间由 Python 转发请求。服务端确认成功才向板子返回成功状态。没有更改 Windows IP、路由或防火墙。实验服务使用明文 HTTP，无认证，只在可信实验网络使用。用 Ctrl+C 停止。

如果地址变化，在 [env_config.h](User/App/Inc/env_config.h) 或通过 ENV_LOCAL_CONFIG 引入的本地头文件调整 ENV_ETH_IP、ENV_ETH_MASK、ENV_ETH_GATEWAY、ENV_HTTP_PEER（有线侧）、ENV_HTTP_HOST（服务端）和 ENV_HTTP_PORT。相应调整 Python 的 --board、--ethernet、--host、--port。若同一局域网可直达服务器，将 PEER 和 HOST 都设为服务器的 IPv4，直接启动原有 tools/lab_server.py 即可。当前不启用 DNS 或 DHCP。

## 代码与构建

- [eth_net.c](User/Net/eth_net.c) 管理 RMII、DMA、ARP、IPv4、Ping 和 TCP。引脚为 PA1/PA2/PA7、PC1/PC4/PC5、PG11/PG13/PG14，PD3 复位 PHY，I²C2 继续使用 PB10/PB11。由应用初始化，不依赖 CubeMX 生成 ETH。重新生成工程时保留这些引脚及 CMake 源文件配置。
- [lwipopts.h](User/Net/lwipopts.h) 设定 NO_SYS=1。FreeRTOS 仍在运行，只有 networkTask 可以调用 lwIP。它约每 2 ms 处理接收和定时器，HTTP 等待期间也持续处理。网络诊断可通过 SWD 读取 eth_stats。
- [env_network.c](User/App/Src/env_network.c) 保留原 JSON 格式、重试和可选 NOR 队列。默认只启用 HTTP，断线期间在 RAM 保留一笔待发记录。ENV_ALLOW_NOR_OUTBOX 默认关闭，启用前先确认外部 NOR 预留区。
- 需要 MQTT 时将 ENV_MQTT_HOST 指向可达的 IPv4 代理服务器，使用独立 MQTT 端口，保留 env/&lt;id&gt;/sample、cmd、ack 和 QoS 1。直连脚本只转发采样 HTTP，不转发 MQTT 和固件包。
- [env_update.c](User/App/Src/env_update.c) 保留 HTTP Range 下载与镜像检查。当前 lwIP 移植没有 TLS，HTTPS 配置会拒绝升级，不会自动转明文。仅限隔离实验网显式设 ENV_OTA_TLS=0、ENV_OTA_ALLOW_HTTP=1 和可直达的 ENV_OTA_HOST、端口及路径才会开放 HTTP OTA。默认关闭。

```powershell
cmake --preset Release
cmake --build --preset Release --parallel 6
```

应用起始 0x08020000，最大 256 KiB。暂存区 0x08060000，备份区 0x080A0000，均为 256 KiB。Bootloader 占用起始 32 KiB，升级日志在 0x08008000 和 0x0800C000，配置在 0x08010000 和 0x080E0000。禁止套用旧的 128 KiB 分区表。重新烧录前核对升级日志和镜像 CRC。

## 2026-12-14 实测

本次先读出整个 1 MiB 片内 Flash，在确认两份升级日志均为空后仅烧录 APP，随后全片回读。应用与 build/LAN-Release/EnvMonitor_F407.bin 相同，APP 分区外全部字节保持原值。本地备份为 build/before-lwip.bin。Release 应用 233812 字节，初次 Ping 3/3。电脑实际收到来自 169.254.29.48 的 HTTP POST，返回 204。boot 72 的 seq 9 起出现 mask 15。仅额外编译验证了 MQTT、实验 HTTP OTA 和 NOR 队列同时启用的 Release 配置，未在板上执行升级。

第三方库来自 [lwIP STABLE-2_2_1_RELEASE](https://github.com/lwip-tcpip/lwip/tree/STABLE-2_2_1_RELEASE)，保留所需源文件、头文件和 [许可证](Middlewares/Third_Party/lwip/COPYING)。
