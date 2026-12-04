# RK3588 轨道巡检 · SocketCAN 监控

可在采用 Linux SocketCAN 的 RK3588 板卡或 Linux 主机运行。程序被动监听标准帧，输出 JSON Lines，便于接入日志平台或本地监控界面。

- **协议接收**　按可配置的三个标准 CAN ID 在内核中过滤心跳、命令和应答。
- **状态跟踪**　使用单调时钟和命令序号，识别设备离线、确认超时和迟到应答。
- **工程结构**　状态机和 Linux SocketCAN 接收分离，状态机可在 Windows 或 Linux 上测试。

## 构建

    cmake -S . -B build
    cmake --build build
    ctest --test-dir build -C Debug --output-on-failure

Linux 构建额外生成 rail-monitor。接入已配置的 can0 时执行：

    ./build/rail-monitor can0 180 181 182

参数依次为接口名、心跳 ID、命令 ID、ACK ID，CAN ID 使用十六进制标准帧。将这些值替换为现场协议定义。命令和 ACK 数据区的前四字节为小端序号，心跳有效期 300 ms，ACK 窗口 100 ms。该协议约定由 src/socketcan_main.c 和 include/monitor.h 定义，可按实际报文调整。监控器一次跟踪一条待确认命令。

## 用 vcan 展示

需要 Linux 的 vcan 内核支持、iproute2 和 can-utils。创建虚拟总线后，一个终端启动监控：

    sudo modprobe vcan
    sudo ip link add dev vcan0 type vcan
    sudo ip link set vcan0 up
    ./build/rail-monitor vcan0 180 181 182

在另一终端发送一组帧，三条命令在同一行执行：

    cansend vcan0 180#01; cansend vcan0 181#2A000000; cansend vcan0 182#2A000000

可见 online、command、ack 事件，序号为 42。停止发送心跳后可看到 timeout 与 online=false。

## 集成范围

本仓库公开了可部署的只读监控与协议状态机。板级 BSP、企业协议、LVGL 页面、设备驱动和现场配置使用各自工程中的实现。程序无 CAN 发帧路径。Windows 上采用 MinGW Makefiles 时，建议把项目置于只含 ASCII 字符的目录。
