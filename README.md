# STM32 环境监测仪

主控为 STM32F407ZGT6。当前版本采用板载以太网与 lwIP，保留 FreeRTOS、LVGL、传感器采集和 Modbus RTU。

[有线直连、HTTP 上报与实板验证](ETHERNET.md) · [历史联调记录](HARDWARE_CHECK.md)

直连电脑后，在仓库根目录运行 `py -3 tools/direct_lan.py`，用 [采样接口](http://192.168.31.109:8080/samples) 查看数据。旧版本的 ESP8266 接线与 AT 测试仅用于历史实验。
