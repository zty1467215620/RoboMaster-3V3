# 哨兵 C 板 · 被动监测工程

这是独立的 STM32F407 应用，复用仓库内 CMSIS 头文件和台架的启动、链接布局。与旧版 STM32Common 的查询协议和节点限制相互独立。旧版只接受每线最多四个 DJI 低组编号和两个达妙候选地址，不适用于本次两块中心板的分组。此应用不链接电机命令模块，不提供驱动、供弹或云台动作控制。未上板、未接 Jetson 实机，未验证板载 IMU 读数。

![模拟界面](dashboard.png)

## 先看演示

在本目录用 Python 3.10+ 运行，Windows 也可双击 Demo.cmd。浏览器访问 http://127.0.0.1:8765 ，Ctrl+C 结束。

~~~sh
python jetson/bridge.py --demo --open
~~~

关节 C 周期性超时是模拟故障。A–D 无轮位含义。演示 ID 和 CAN 口分配仅用于软件测试，不作为实车改号、接线或放行依据。

## 硬件核对

| 队内描述 | 数量 | 当前判断 |
|---|---:|---|
| 四个全向轮 | 4 | M3508 配 C620，按每轮一台登记 |
| 供弹盘下方 | 1 | M2006 配 C610 |
| 车轮与底盘间的四个摆臂 | 4 | 达妙，采购简称 J4340P，铭牌后缀未核 |
| 云台旋转 | 1 | 达妙，第五台的具体型号未知 |

五台达妙接同一块中心板，其余电机接另一块，两块均接 C 板。中心板是否直接转接 CAN、各自连接哪一口、实际 ID、是否有额外设备和报文频率尚未确认。10 个用途已说明。旧表中另 2 台 M3508、1 台 M2006、2 台 MG4010 的去向和新增达妙的来源均待核，不推定为备件或替换。旧版 62.1% 负载估算不沿用。

[大疆 C 板手册](https://rm-static.djicdn.com/tem/35228/RoboMaster%20%20%E5%BC%80%E5%8F%91%E6%9D%BF%20C%20%E5%9E%8B%E7%94%A8%E6%88%B7%E6%89%8B%E5%86%8C.pdf) 描述板载 BMI088。[达妙 J4340P-2EC](https://www.damiaokeji.com/index.php?c=show&id=101) 集成驱动器。第五台未识别，不外推型号。

## 编译与数据路径

从仓库检出完整目录，在 Sentry 目录执行 PowerShell 的 ./build.ps1。使用 STM32CubeIDE 或 PATH 中的 arm-none-eabi-gcc 与配套 size，输出 build/sentry.elf。独立入口为 firmware/main.c，启动地址 0x08000000，无引导区偏移。请先核对板卡版本、启动布局、时钟、引脚和接口占用，保留原固件。

- 参考本仓库 StandardRobotpp 的 .ioc，假设 12 MHz HSE，内核 96 MHz，APB1 24 MHz。CAN1 PD0、CAN2 PB5 为接收引脚，双路均假设 1 Mbit/s 经典 CAN。静默模式无 ACK，无主动查询，TX 脚未复用。孤立节点或仅应答式设备可能没有有效报文。
- USART6 PG14 仅发送，115200 8N1。串口专用，须先核对电平和载板引脚。Jetson 只读取，系统设备名由现场确定。无 USB CDC、ROS 2 节点或双向控制。
- 记录前 24 个总线与标准 ID 组合，忽略扩展帧和远程帧。满表不替换，重新启动才清空。丢弃数含非法长度、满表及 FIFO 溢出事件，不能等同准确丢帧数。错误锁存为被动错误或总线关闭。轮询时间是取出帧的时间。帧率是标准数据帧接收量，未换算负载。20 ms 提示仅用于观察。

## Jetson / Linux

完整仓库含 pyserial 3.5，单独部署 jetson 文件夹可用 python3 -m pip install pyserial==3.5。以下串口名仅为示例。先不传 --map 观察原始帧，确认后按 demo.json 的格式自建 actual.json。键由总线号、冒号和三位大写十六进制 ID 组成。只登记核实过的设备。未曾出现的已登记节点显示“未收到”。

~~~sh
python3 jetson/bridge.py --serial /dev/ttyUSB0 --record run01.jsonl
python3 jetson/bridge.py --serial /dev/ttyUSB0 --map actual.json
python3 jetson/bridge.py --replay run01.jsonl --map actual.json
~~~

每次只运行一个服务。记录文件以独占新建模式打开。回放固定 10 Hz，不重现原始停顿，回放结束保留快照。仅绑定本机，远程查看可用 SSH 本地端口转发。GET /api/status 输出 JSON，600 ms 未收到合法快照即判定数据源中断。串口打开失败每秒重试。日志是快照，不能替代逐帧抓包。

## 帧协议 v1

每 100 ms 一帧，小端，总长度 32 + 18N，最大 464 字节。0–1 为 ASCII RM，2 版本，3 节点数，4–5 总长，6–7 循环序号，8–11 毫秒，12–19 双总线接收计数，20–27 双总线丢弃计数，28 错误锁存低两位对应 CAN1/2，29 保留。从 30 起每项依次为总线与 DLC 各 1 字节、ID 与帧龄各 2 字节、累计计数 4 字节、原始数据 8 字节。帧龄饱和到 65535 ms。末尾 CRC16/CCITT-FALSE 小端，覆盖此前所有字节。该接口不接受下行包。

## 回归

- python -B tests/check.py 需要桌面 gcc、Python 和 pyserial。运行 C 编码器与 Python 解码、分片和损坏恢复、时间回绕、满表、串口模拟、记录与 HTTP 检查。
- node tests/ui.cjs 需要 Node.js、Playwright 和 Edge。覆盖演示、筛选、快照导出、单节点超时、未出现节点、移动宽度和服务断流。截图在 build 下。
- 现场下一步为比对两块中心板的信号路径，核对总线与设备编号，保存只读日志，再结合铭牌解码物理量。离线结果不能证明实车通信、保护响应或机械安全。
