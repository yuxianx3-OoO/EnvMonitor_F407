# 探索者 F407 环境监测仪联调

> **当前版本请先读 [有线直连与分区说明](ETHERNET.md)。** 2026-12-14 起使用 lwIP 和板载以太网，串口查询用 `eth`。下文 ESP8266、128 KiB 分区与旧刷写步骤仅作历史记录，不适用于当前固件。

从工程根目录执行 `cmake --preset Debug` 和 `cmake --build --preset Debug`。按实际设备选择下载器和串口。USB_UART 使用 115200、8N1，无流控，命令以 LF 结束。

| 命令 | 现象或结果 |
|---|---|
| `lcd` | 输出控制器 ID 和启动时一帧纯色填充的毫秒数。驱动支持 0x9341。其他 ID 请记录后匹配面板手册。 |
| `lcdtest` | 在显示任务中执行一次三色填充、四方向画线、升级界面演示，然后恢复传感器显示。 |
| `status`、`stacks`、`cpu` | 电压、串口计数、任务历史最小剩余栈和 CPU 占用。 |
| `loglv 2`、`save` | 修改按键日志等级，显式保存后复位可恢复。设置相同值时跳过写入。 |
| `nor`、`append`、`last` | 先读 SPI1 NOR 的 JEDEC ID。append 在已预留的末尾 8 KiB 保存一条电压及运行时间并逐字节比对。last 读取最新记录。 |
| `esp`、`sync` | 联网任务经 USART2、115200、8N1 发 AT，`sync` 中探测状态 2 表示收到 OK，4 表示失败或重试。PA2 接模块 RX，PA3 接模块 TX，共地并隔离 USART2 板载 RS232/485 收发器。 |
| `modbus` | 启用 USART6、9600、8N2，PC6 TX、PC7 RX。接匹配的 3.3 V USB-TTL 交叉线或带自动方向的 RS485 转换板。默认地址 1。 |
| `ota` | 请求从已配置的地址获取固件包。用 `sync` 查看升级状态 0 空闲、1 连接、2 下载、3 校验、4 失败、5 试运行。 |

## 存储边界

| 起始地址 | 扇区 | 用途 |
|---|---|---|
| 0x08000000 | 0–4 | BootLoader |
| 0x08020000 | 5 | App，128 KiB |
| 0x08040000 | 6 | OTA 暂存 |
| 0x08060000 | 7 | 上一版本备份 |
| 0x08080000、0x080A0000 | 8、9 | 交替追加升级进度与启动状态 |
| 0x080C0000、0x080E0000 | 10、11 | 掉电配置双副本 |

应用镜像统一链接到 0x08020000。BootLoader 校验向量和 CRC，保存旧版本后安装暂存镜像。试运行版本收到采集、显示和日志心跳且运行满 10 秒后提交。试运行期间复位会恢复旧版本。元数据或镜像无法恢复时停在 BootLoader，使用 ST-LINK 重刷。首次安装前备份整片 Flash，并核对要占用的扇区。推荐将应用 BIN 写到 0x08020000，构建生成的 BIN 使用 0xFF 填充节间空洞。现场重新烧录应用时，同一套升级元数据应匹配该应用的 CRC，否则 BootLoader 会进入恢复状态。

外部 NOR 使用 PB14 片选、PB3 时钟、PB5 MOSI、PB4 MISO。append 仅适用于确认可占用末尾两扇区的 16 MiB 兼容芯片，覆盖范围 0xFFE000 至 0xFFFFFF，每 128 条滚动擦除一个扇区。现有外部 Flash 可能带有字库或其他资源，启用写入前应核对资源布局并备份。默认开机不擦写两种 Flash。

## 上位机

安装 pyserial 后使用下列命令，将 COMx 换成对应端口，并关闭占用同一端口的串口助手。

```powershell
py -3 tools/board_check.py monitor COMx
py -3 tools/board_check.py esp COMx
py -3 tools/board_check.py soak COMx --hours 72 --output run72h.jsonl
```

monitor 验证 100000 字节循环序列，测试丢字节导致超时时复位后重试。esp 使用独立 USB-TTL 直接连接装有 AT 固件的模块，记录固件、工作模式和入网信息。soak 每分钟记录串口可达性和栈水位；断网补传、复位原因和硬件精度需单独取证。

Modbus RTU 支持 03、06、10，保留项目现有协议实现。寄存器 0 是电压 mV，1、2 可读写，3 是易失从机地址。4 至 13 对应有效掩码、温度 ×10、湿度 ×10、光照 ×10、气压高/低字、TVOC 高/低字、版本和升级状态。温度为有符号 16 位，气压单位 Pa，TVOC 单位 ppb。命令 `modbus 19200 1` 可改波特率和地址。PC 回归使用 GCC，或在 Visual Studio 开发终端设置 `CC=cl.exe` 后执行 `py -3 tools/test_protocol.py`。

## 任务和网络

FreeRTOS 用 SysTick 和 heap_4。HAL 继续用 TIM6，TIM5 提供 10 kHz 的 CPU 占用计数。KEY、接收、采集、联网为普通优先级，日志和看门狗为低于普通，显示为低优先级。RTC 信号量记录采样请求。显示和上报各用两项快照队列，满时丢旧项并计数。事件位 0/1/2 分别表示采集、显示和网络就绪，位 3 为周期服务请求，位 4–6 为采集、显示和日志心跳。定时器只通知联网任务，独立看门狗任务收齐心跳后喂狗。

`cpu` 报各任务累计 CPU 占用和栈水位，`sync` 报队列丢弃数、RTC 溢出数、I2C 最长锁等待及联网/升级状态。联网与升级参数放在项目外的私有头文件，通过 `cmake --preset Release -DENV_LOCAL_CONFIG=<头文件绝对路径>` 接入。宏名见 `User/App/Inc/env_config.h`。默认留空，板子可以离线运行。

ESP8266 使用 USART2 和带相应 MQTT 命令的 ESP-AT 固件。MQTT 以 QoS 1 发布到 `env/<id>/sample`，订阅 `env/<id>/cmd`，支持 `threshold 500` 和 `ota`，回复发到 `env/<id>/ack`。MQTT over TCP 用于受控实验网络。HTTP POST 可作为备用通道。上报 JSON 包含设备 ID、RTC 备份域中的启动序号、采样序号、毫秒时间戳、有效位及定点传感器数据。服务端按 `(id, boot, seq)` 去重。

允许占用外部 NOR 的 `0xFEE000–0xFFDFFF` 后，将 `ENV_ALLOW_NOR_OUTBOX` 置 1。256 条持久队列按 10 秒间隔可容纳约 42 分钟记录。启用前核对字库和其他板载数据的分布。实验服务 `py -3 tools/lab_server.py --host <电脑局域网地址>` 支持上报去重和 Range 下载，用于隔离的实验网络。

## 固件包

局域网联调的 MQTT 服务使用 `node tools/mqtt_lab.cjs <局域网IP> 1883 env-lab`，依赖装在 `build/mqtt`，密码通过 `ENV_LAB_MQTT_PASSWORD` 环境变量传入。HTTP 配置启用时，以服务器确认入库为准清除 Flash 待发记录，并在 MQTT 在线时镜像发布。串口 `outbox` 显示缓存开关和待发数，负值分别表示读取失败或存在未知记录。

MQTT 升级命令支持 `ota <版本> <字节数> <十六进制CRC32> <URL>`，URL 必须匹配已配置的服务器和路径。使用 `tools/firmware_package.py verify` 读取这三个镜像字段。

```powershell
cmake --build --preset Release
py -3 tools/firmware_package.py pack build/Release/EnvMonitor_F407.bin build/Release/EnvMonitor_F407.env --version 1
py -3 tools/firmware_package.py verify build/Release/EnvMonitor_F407.env
```

ENV1 头为小端 24 字节，顺序为魔数、递增版本整数、链接基址、有效长度、载荷 CRC32、前 20 字节 CRC32。发布时让包版本与 `ENV_FW_VERSION` 一致。设备按 1024 字节下载并保存已写偏移，服务端须提供稳定内容、Content-Length 和续传所需的 206 Content-Range。默认 HTTPS，ESP-AT 中须预置服务器 CA。HTTP OTA 需显式开启实验选项。CRC 用于完整性检查，正式发布还需固件签名。手册的 1 MiB 镜像需要更大的镜像存储布局，本板三份镜像各 128 KiB。

## 实板联调记录

- Debug 和 Release 构建通过。实板最终运行 Release。首次写入前通过 ST-LINK 保存了 1 MiB 片内 Flash 到 `build/before-m10-m19.bin`。
- COM15 的 100000 字节接收测试为零错字节、零软件溢出。LCD 识别为 ILI9341，启动整屏纯色填充约 23 ms。AHT10 探测成功，外部 NOR JEDEC ID 为 EF4018。缺参数、越界参数和未知串口命令均返回错误，之后仍可查询状态。
- 采集任务历史最小剩余栈 1560 B，配置 3072 B。联网任务离线探测期间历史最小剩余栈 2000 B，配置 3072 B。开启 Wi-Fi 后需重新读取栈水位。
- 通过 SWD 预置暂存区和升级日志，实板确认正常镜像安装，故障镜像跑飞后由 IWDG 复位并恢复上一版本。该检查覆盖 BootLoader 安装和回滚，网络下载和中途断电续传仍需实板联调。
- PC 端 Modbus 用例执行 1000 轮读写并覆盖异常码，HTTP 实验服务通过重复 POST 去重和文件 Range 检查。实板 USART2 探测未收到 ESP8266 的 AT OK，AGS10 启动读取返回 I2C 错误 0x20。Wi-Fi、真实 Modbus 总线、四路采集、断网补传和 72 小时稳定性仍待验收。

## M14–M19 系统链路

M17 实板网络升级已验证。版本 1 通过 ESP8266 下载 65,228 字节的版本 2 镜像，服务端观察到初次 GET 200 和自动重连后的 Range 206。升级日志依次记录下载、暂存完成、拷贝、试运行及确认。App 分区回读与包载荷逐字节一致，CRC32 为 20CCA12A，已确认版本为 2、失败计数为 0。升级后启动编号 28 继续上报。MQTT 下发 `threshold 543` 收到 `threshold saved`，升级重启后从片内 Flash 读回阈值 543 ppb。物理断电续传仍需专项验收。

M18 网络故障注入已验证。使用仅在试运行时停喂狗的版本 3（65,248 B，CRC32 C1FED7ED）经 ESP8266 下载。日志序号 136–140 记录暂存完成、拷贝、试运行、恢复、确认。复位寄存器记录了 IWDG 复位，失败计数加 1，最终确认版本为 2。运行区回读与原版 2 载荷逐字节一致，CRC32 20CCA12A。服务器在回滚后收到新启动编号 30 的连续上报。服务器下载地址已恢复提供版本 2。测试宏 `ENV_TEST_TRIAL_NO_FEED` 只用于独立测试构建。

M19 快速联调已开始。回滚后在 COM15 读到 ILI9341，运行 100,000 字节接收测试，错字节和溢出均为 0。完整传感器链路和 72 小时验收待完成。

```mermaid
flowchart LR
    Sensors[四路 I2C 传感器] --> Capture[采集任务]
    Capture --> LCD[显示任务]
    Capture --> Registers[Modbus 寄存器]
    Capture --> Queue[上报队列]
    Queue --> NOR[外部 Flash 待发缓存]
    NOR --> ESP[ESP8266]
    ESP --> HTTP[HTTP 服务与 SQLite]
    ESP --> MQTT[MQTT Broker]
```

```mermaid
sequenceDiagram
    participant RTC as RTC
    participant Sensor as 采集任务
    participant Display as 显示任务
    participant Network as 联网任务
    participant Server as 服务器
    RTC->>Sensor: 释放采样信号量
    Sensor->>Display: 推送显示快照
    Sensor->>Network: 推送上报快照
    Network->>Network: 先写 NOR 待发记录
    Network->>Server: HTTP POST
    Server-->>Network: 入库后返回 204
    Network->>Network: 标记已确认
```

```mermaid
flowchart TD
    Notice[升级通知] --> Download[分块下载到暂存区]
    Download --> Verify{头部和 CRC 正确}
    Verify -->|是| Backup[BootLoader 备份旧镜像并安装]
    Verify -->|否| Ignore[保留当前镜像]
    Backup --> Trial{试运行收到任务心跳}
    Trial -->|是| Confirm[确认新版本]
    Trial -->|复位或超时| Restore[恢复旧版本]
```

演示顺序为四路采集与显示、MQTT 下发阈值、断网积压与恢复补传、最后演示 OTA 安装与回滚。说明两个关键点。设备使用采样时间和序号标识每条记录，HTTP 入库确认后才释放对应的缓存。BootLoader 在安装前备份当前镜像，试运行失败时从备份恢复。
