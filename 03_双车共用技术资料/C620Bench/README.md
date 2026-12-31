# C620 CAN1 台架验证

反馈固件 `c620-feedback` 使用 CAN1 正常模式接收并应答 CAN 帧，读取 `0x201` 到 `0x208` 的 C620 反馈。程序不发送电流指令。接一套 C620 和 M3508 时，C 板显示绿色，并能通过调试器看到 ID 1 的反馈计数增长。

## 接线和烧录

1. 断开台架电源，把 M3508 固定在刚性台架上。通过三相线和 7-pin 数据线连接一套 M3508 和 C620，其余三套留到单轮验证通过以后再接。
2. 配对两只 XTARK DAPLink。电脑端接 USB，车端按标识接 C 板的 `SWDIO`、`SWCLK` 和 `GND`。若探针需要目标电压参考，按探针文档确认其 `VTref` 后接 C 板 `3.3 V`。核对探针供电模式和线序。
3. 烧录时给 C 板供电，保持 C620 动力支路断开。在 Windows PowerShell 中进入本目录，先运行探测命令。确认探测到 C 板后，再执行烧录。烧录会覆盖 C 板原有固件的启动区。

   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File .\flash.ps1
   powershell -NoProfile -ExecutionPolicy Bypass -File .\flash.ps1 -Program
   ```

   脚本使用本机 STM32CubeIDE 的 OpenOCD 和 CMSIS-DAP。也可以使用已配置的 STM32F407 SWD 环境烧录 `build/c620-feedback.hex`，用 `build/c620-feedback.elf` 加载调试符号。

4. 请老师或有经验的队友协助首次上电。断电时接好中心板 XT60、C 板和 C620 各自的 XT30 支路，以及 C 板 CAN1、中心板和 C620 的两芯 CAN 线。核对极性、CANH/CANL 和终端。用有总断电开关的 24 V 限流台架电源供电，电机周围保持空旷。C620 先设为 ID 1，修改 ID 后重新上电。

## 观察结果

| C 板灯色 | 含义 |
|---|---|
| 蓝 | 等待有效的 C620 CAN 反馈 |
| 绿 | 当前只有 ID 1 的有效反馈 |
| 黄 | 收到其它 ID 或多个 ID，检查电调编号和接线 |
| 红 | 初始化故障、CAN 错误被动或总线关闭，或此前收到的反馈已全部超时 |

在调试器 Watch 中展开 `c620_feedback[0]`，观察 `frame_count`、`rotor_angle`、`rotor_rpm` 和 `temperature_c`。索引等于电调 ID 减 1。`rotor_rpm` 是减速前的转子转速。`c620_active_ids` 的 bit 0 对应 ID 1，最近 100 ms 内有有效反馈时该位为 1。`c620_can_esr` 是 CAN1 错误状态寄存器，`c620_rx_overruns` 统计接收 FIFO 溢出次数。使用运行中刷新查看计数变化。

## 第二阶段，单电机点动

点动固件 `c620-jog` 使用 C 板的用户键 `KEY`。每次上电只允许识别到一台电调，ID 可以是 `1` 到 `4`。收到它的反馈并确认转子接近静止后，按住 `KEY` 至少 30 ms 才会产生一次脉冲。每次脉冲最多 120 ms，转矩电流指令约 0.49 A。松键、反馈超过 20 ms 未更新、转子反馈达到 300 rpm 或 CAN 故障会取消非零输出。再次点动需要先松开按键。

1. 测试只接一套 C620 和固定在台架上的空载 M3508，拆下麦轮。请老师或有经验的队友在场，并把能直接切断电调供电的开关放在手边。
2. 烧录时断开电调动力支路，让 C 板通过 Micro-USB 供电。用下面的命令选择点动固件。普通 `-Program` 仍会选择反馈固件，可用它恢复反馈模式。

   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File .\flash.ps1 -Program -Firmware jog
   ```

3. 首次点动前，保持 `KEY` 松开，按此前验证过的接线给单套动力系统上电。看到 C 板亮绿灯、确认电机静止后，再按一次 `KEY` 并松开，观察是否只发生短暂动作。电机通电时避免打断点或暂停固件。如果出现超出预期的转动，用电源开关切断电调供电。

切换电机前先断电，接好下一套后重新启动 C 板。如果 C 板亮黄灯，检查是否接入多台电调或使用了 `1–4` 之外的 ID。红灯表示出现 CAN 故障、反馈超时、接收溢出或发送异常等情况，应先断开电调动力电源再排查。

## 第三阶段，四路 CAN 反馈验收

先断开全部电调的动力电源，由 Micro-USB 给 C 板供电并恢复反馈固件。请老师或有经验的队友协助固定轮组、核对接线和上电。逐个设置电调 ID 为 `1`、`2`、`3`、`4`，每个设置完后重新上电确认编号，再断电将四路并入 CAN1。建议在电调和线束两头贴上编号。

在四个电调都上电后运行只读检查。脚本读取两次在线掩码、各 ID 的帧计数和转子转速，并检查 CAN 状态是否异常。两个样本的在线掩码都应为 `0xF`，四路反馈计数应各自增长。反馈版收到多路反馈时，C 板亮黄灯是预期状态。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\flash.ps1 -Program -Firmware feedback
powershell -NoProfile -ExecutionPolicy Bypass -File .\flash.ps1 -ReadCan
```

第一条命令在动力电源断开时执行。第二条命令用于接线完毕后的反馈验收，只读取 C 板数据。

## 第四阶段，无线串口控制

电脑端 XTARK 调试器的虚拟串口（当前为 `COM8`）通过无线链路连接车端调试器。车端 `TXD` 接 C 板外壳 `UART2` 第 1 针 `RXD`，`RXD` 接第 2 针 `TXD`。保持现有共地和供电，串口为 115200 baud、8N1。固件通过 CAN1 控制 C620 ID 1–4。

在四个 C620 的动力断开、C 板和调试器保留供电时，可以构建、烧录和执行无动力验证。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -Remote
powershell -NoProfile -ExecutionPolicy Bypass -File .\flash.ps1 -Program -Firmware remote
powershell -NoProfile -ExecutionPolicy Bypass -File .\remote-control.ps1 -Check -PortName COM8
```

验收脚本检查 C 板回传的数据、收到的指令计数，以及四个 C620 都离线时固件拒绝使能和速度指令的行为。

上位机启动命令：

```powershell
powershell -NoProfile -STA -ExecutionPolicy Bypass -File .\remote-control.ps1 -PortName COM8
```

台架上的四台电机固定好后再接通动力。在上位机中选择串口并点 **Connect**。确认四路在线、转子静止且窗口显示可以使能后，选底盘模式和转子目标转速，再点 **Enable**。

- 单电机模式用 **W/S** 测试选中电机的正负转子转速。轮位为 1 左前、2 右前、3 左后、4 右后。
- 四轮模式用 **W/S**、**A/D**、**Q/E** 分别测试前后、横移和原地转向的轮速组合。逻辑正号按转子反馈定义。轮子装好后根据实际安装方向核对符号和车体运动。
- 松开按键将目标归零，**空格**、**Stop**、窗口失焦或关闭串口都会撤销使能。每条使能或速度指令使用 C 板刚发出的单次令牌。固件独立检查 150 ms 指令超时、任一轮反馈掉线和超速，恢复后需要重新使能。
- 台架固件将目标限制在 ±300 转子 rpm，输出限制在 ±1200 C620 原始电流单位，约 ±1.46 A 转矩电流。零目标时电流指令为零，电机自由减速。

## 重新构建和主机测试

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -Jog
gcc -std=c11 -Wall -Wextra -Werror -pedantic test_feedback.c feedback.c -o build/test_feedback.exe
.\build\test_feedback.exe
gcc -std=c11 -Wall -Wextra -Werror -pedantic test_jog.c jog.c -o build/test_jog.exe
.\build\test_jog.exe
gcc -std=c11 -Wall -Wextra -Werror -pedantic test_remote.c remote.c -o build/test_remote.exe
.\build\test_remote.exe
powershell -NoProfile -ExecutionPolicy Bypass -File .\test_remote_host.ps1
```

构建工具优先使用 PATH 中的 `arm-none-eabi-gcc`，其次查找 `C:/ST` 下的 STM32CubeIDE 工具链。也可给 `build.ps1` 传 `-ArmGcc` 和编译器完整路径。

- [RoboMaster C 板用户手册](https://rm-static.djicdn.com/tem/35228/RoboMaster%20%20%E5%BC%80%E5%8F%91%E6%9D%BF%20C%20%E5%9E%8B%E7%94%A8%E6%88%B7%E6%89%8B%E5%86%8C.pdf)
- [RoboMaster C620 使用说明](https://rm-static.djicdn.com/tem/17348/RoboMaster%20C620%20Brushless%20DC%20Motor%20Speed%20Controller%20V1.01.pdf)

## 本地 HTML 上位机

双击同目录的 **启动上位机.cmd**，在桌面 Edge 或 Chrome 打开上位机。关闭原上位机的串口连接，在网页点 **连接串口**，选择车端链路对应的 COM8。服务仅监听本机 127.0.0.1 的 8765 端口。关闭启动窗口可退出服务。

- **遥控操作**支持双摇杆和键盘。使用摇杆时，该摇杆接管对应方向，另一个方向仍可使用键盘。速度以电机转子 rpm 表示。四轮模式按同一比例缩放到设置的转速上限。
- **定值测试**可分别输入四轮目标、基线和保持时间，保存预设，填写工况及可选末段误差容限。点击开始会请求使能，收到目标回显后才开始计时。停止输出后继续记录约 1 秒的滑停反馈。
- **测试报告**保存于本机当前浏览器。可回看历史、导出 HTML（含波形，可打印为 PDF）及原始 CSV。清理浏览器站点数据会删除本地历史。间断或中止记录可导出。
- 旧遥控固件支持转速和使能回显。扩展固件增加配对的 0xC6 0x22 遥测帧，包含板载毫秒时钟、序号、四路电流原始值、温度和停机原因。未收到扩展字段时界面显示空值，报告使用主机接收时钟。
- 使用 build.ps1 -Web 构建 build/c620-web.elf。安装扩展固件前先停止控制，断开四路 C620 动力并单独给主控和调试器供电。flash.ps1 -Program -Firmware web 使用扩展固件镜像。

## 四路速度环调参

使用 build.ps1 -Tune 构建 c620-tune.elf，安装时选择 flash.ps1 -Program -Firmware tune。调参版以 40 Hz 回传参数和反馈，速度环每 5 ms 更新。控制器在未使能且四路反馈绝对值均不超过 10 rpm 时接受单轮写入。上位机显示回读结果。重启主控恢复 Kp 6、Ki 0.03125、Kd 0、滤波和斜坡关闭。

Ki 为每周期积分增益，Kd 对测量值差分。滤波使用一阶低通，斜坡按从 0 到 300 rpm 的用时标定。零目标和解除使能直接释放电流。以相同目标、基线、保持时间和备注重复测试，报告页自动对比上一次已完成测试的末段标准差。历史报告的采样频率可能不同。
