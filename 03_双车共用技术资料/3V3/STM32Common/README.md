# 3V3 双车 STM32 公共电控框架 v0.1

当前交付为 C11 库、F407 静默接收适配层、主机仿真及只读调试工具。两份 ELF 仅验证链接。linkcheck.c 不启动外设，不能当作上车固件。尚未确认 A 型板芯片、时钟、引脚或板载收发器。无实车测试。

## 复现与产物

在此目录打开 PowerShell。需要 Windows GCC、Python 3.10+，交叉编译使用 STM32CubeIDE ARM GCC。项目本机已在 build/serial_lib 安装 pyserial 3.5。复制到新机器可先运行 python -m pip install --target build/serial_lib pyserial==3.5。

~~~powershell
.\test.ps1
.\arm.ps1
~~~

- test.ps1 先读取 [CAN 规划源](../CAN/can_plan.py) 生成 [profiles.c](src/profiles.c)，随后用候选表 CSV 核对 C→Python 传输结果。修改节点请先改规划源并重新运行 can_plan.py。不要直接编辑生成文件。
- arm.ps1 引用同一工作区的 C620Bench 启动文件、链接脚本和 StandardRobotpp 的 STM32F4 HAL/CMSIS。生成 [ARM 静态库](build/librobot_f407.a) 和两个链接验证 ELF，检查 monitor_poll 存在、HAL_CAN_AddTxMessage 未链接。使用 Cortex-M4 Thumb 默认软浮点 ABI。移植到不同 HAL、浮点 ABI 或芯片时从源文件重编。
- [主机测试](tests/test.c) 在 Windows 上执行状态机与编解码。逐台注入反馈缺失、坏帧与间隔过长，测试跨计时回绕、总线错误、急停、源切换、遥控断流、控制周期跳变、恢复确认、事件覆盖与组帧边界。
- [接口测试](tests/interface.py) 以文件连接 Python 请求与 C 侧应答，再经 pyserial loop:// 回读，检查 CRC、截断、序号、索引、非法操作和节点映射。示例 [哨兵](build/sentry-demo.json) / [重装](build/heavy-demo.json) 的 PERMITTED 为测试人工构造，bad_queries=3 为故意注入。没有物理串口或控制板参与。

## 接入边界

[接口定义](src/robot.h) · [设备与状态机](src/robot.c) · [电机编解码](src/motor.c) · [HAL 适配层](port/monitor.c)

1. 核心按单线程、单写者设计，Robot 和 Profile 须持续有效。使用同一单调毫秒时基，顺序处理原始帧、总线和急停、可信遥控来源，随后调用 tick。中断需通过队列传递事件与原始接收时间，不能与主循环同时改写结构。只在收到新的合法遥控帧时调用 remote，禁止从缓存重复刷新。默认无遥控，保持闭锁。
2. 适配层由板级工程提供已启动的 CAN1/CAN2 静默句柄、独立滤波器和 FIFO0、专用调试 UART 8N1。monitor_init 成功后循环调用 monitor_poll。UART 采用寄存器轮询，不与 DMA 或其他收发任务共用。轮询时间戳取出队时刻，积压、丢帧及调度需实测。静默监听不提供 ACK，也不会主动查询从机。只有一端电机和静默监听器时不能据此判定设备故障。
3. 每条总线的节点独立，mask 第 i 位对应 profiles.c 中该车第 i 个节点，从 0 计。bad 表示格式不符，good 表示可解析。达妙状态非 1 或 M2006 尾字节非零保守闭锁，具体固件需核验。DM 物理量转换要求逐台传入已核实量程。LK 速度电流保留原码。尚未校准编码器零位、角度展开、传动比、电流或温度阈值。
4. 八字节标准数据帧，DJI 1–4 一组；DM 5/6、反馈 0x55/56；LK 0x141。三个命令打包器仅作内存序列化测试，拒绝超限值，失败后清空输出。绝不能把空帧或全零载荷当成跨品牌停车指令。无 HAL 发送、参数写入、使能、校零或刷写流程。

## 故障与恢复

- 预研值为反馈和控制周期各 20 ms、遥控 500 ms、中立保持 250 ms。超时条件为大于阈值。所有配置节点都视为必需，非闭环台架缺少节点时会闭锁。hz 是计划反馈频率，未作为发送调度器。20 ms 不代表硬件允许的最大响应时延。
- LOCKED → WAIT_NEUTRAL → READY → PERMITTED。故障、输入源改变或停止请求撤销许可。完整反馈恢复后，持续停止并保持中立，随后仅接受同一来源在中立时释放停止并明确确认。调试口不能授权。每次打包前重新检查反馈和循环时效。事件环保留最近 16 次状态或故障变化。STOP 为进入停止时的事件，持续停止状态另看 stop。
- 许可只约束本库生成下一帧。该机制不能撤回已发指令，也不能处理 MCU 完全卡死时的实际停机或关节支撑。仍需独立看门狗、执行器超时验证与机械卸力评审。遥控具体协议、导航、舵机、电容及闭环控制尚未接入。

## 只读上位机接口

[Python 查询器](tools/monitor.py) · [C 解析器](src/debug.c)。串口只接专用调试口。默认 115200，端口由调用方显式指定。每次读取状态、两条总线、全部设备及最近 16 条事件，输出逐行 JSON。示例仅说明语法，COMx 并非自动识别到的端口。

~~~powershell
python tools/monitor.py --port COMx --baud 115200 --repeat 10
~~~

查询逐条往返，等待完整应答后再请求下一条，整组并非同一瞬间快照。请求 6 字节为 A5、操作、索引、序号、CRC 低高字节。应答 40 字节为 5A、操作、索引、序号、4 字节时刻、30 字节负载、CRC 低高字节。多字节小端，CRC16 初值 FFFF、多项式 1021、不反转、不异或，覆盖末两字节之前的内容。无效帧不回复。1 查询总览，2 按节点索引，3 按最近事件倒序，4 按总线索引 0/1。字段偏移见 Python unpack。主机采样率受串口限制，不能作为 CAN 实时抓包替代。
