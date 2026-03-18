# 软件UART (Soft_UART)

## 1. 概述

软件UART模块使用STM32F407的GPIO和定时器模拟UART通信，无需硬件UART外设。

### 主要特性

| 参数 | 值 |
|------|-----|
| 波特率 | 9600 |
| 数据位 | 8 |
| 停止位 | 1 |
| 校验位 | 无 |
| 通信模式 | 半双工 |

### 硬件资源

| 功能 | 引脚 | 配置 |
|------|------|------|
| TX (发送) | PD3 | GPIO输出 |
| RX (接收) | PD2 | EXTI中断 |
| 定时器 | TIM6 | 周期中断 (52us) |

## 2. 工作原理

### 2.1 发送时序

```
        起始位  D0    D1    D2    D3    D4    D5    D6    D7   停止位
          |
          v
    ____  ___________________________________________________________
   | 0  |  1  |  0  |  1  |  1  |  0  |  0  |  1  |  0  |     1      |___
         |-----|-----|-----|-----|-----|-----|-----|-----|-----|-----|
           1位   1位   1位   1位   1位   1位   1位   1位   1位    1位
```

- 空闲时TX为高电平
- 发送起始位(低电平)启动传输
- 按LSB顺序发送8位数据位
- 发送停止位(高电平)结束传输

### 2.2 接收时序

```
        起始位  D0    D1    D2    D3    D4    D5    D6    D7   停止位
   ____
  |    |____|____|____|____|____|____|____|____|_____________________
        |-----|-----|-----|-----|-----|-----|-----|-----|-----|-----|
          |    |    |    |    |    |    |    |    |    |    |
        采样点1  2    3    4    5    6    7    8    9    10
                 (每隔1位采样一次)
```

- RX引脚下降沿触发EXTI中断，检测起始位
- 等待1.5位时间后开始采样(避开起始位不稳定区域)
- 每隔1位时间采样一次
- 采样点在数据位中间位置，保证数据稳定

### 2.3 定时器配置

```
系统时钟: 84MHz
分频系数: 84 (PSC = 83)
计数器频率: 84MHz / 84 = 1MHz (1us/计数)

半位时间: 52us
周期值: 52 - 1 = 51 (ARR = 51)

中断周期: 52us ≈ 19231 次/秒
```

## 3. API说明

### 3.1 Soft_UART_Init

```c
void Soft_UART_Init(void);
```

**功能**: 初始化软件UART

**说明**:
- 配置TX引脚为高电平(空闲状态)
- 关闭TIM6定时器

### 3.2 Soft_UART_SendBytes

```c
void Soft_UART_SendBytes(uint8_t* data, uint8_t len);
```

**参数**:
- `data`: 发送数据指针
- `len`: 数据长度

**说明**:
- 阻塞函数，等待前一次发送完成
- 将数据复制到发送缓冲区
- 启动定时器开始发送

### 3.3 Soft_UART_GetChar

```c
uint8_t Soft_UART_GetChar(uint8_t* ch);
```

**参数**:
- `ch`: 接收数据存储地址

**返回值**:
- `1`: 读取成功
- `0`: 缓冲区为空

**说明**: 非阻塞函数，立即返回

## 4. 扩展API函数

### 4.1 字符串打印

#### Soft_UART_PrintString
```c
void Soft_UART_PrintString(const char* str);
```
发送字符串。

#### Soft_UART_Println
```c
void Soft_UART_Println(const char* str);
```
发送字符串并自动添加 `\r\n` 换行。

#### Soft_UART_PutChar
```c
void Soft_UART_PutChar(char ch);
```
发送单个字符。

### 4.2 数字打印

#### Soft_UART_PrintUint
```c
void Soft_UART_PrintUint(uint32_t num);
```
发送无符号十进制整数。

#### Soft_UART_PrintInt
```c
void Soft_UART_PrintInt(int32_t num);
```
发送有符号十进制整数，自动处理负数。

#### Soft_UART_PrintHex
```c
void Soft_UART_PrintHex(uint32_t num, uint8_t len);
```
发送十六进制数。

| 参数 | 说明 |
|------|------|
| `num` | 数字值 |
| `len` | 显示位数(2=8bit, 4=16bit, 8=32bit) |

#### Soft_UART_PrintHexEx
```c
void Soft_UART_PrintHexEx(uint32_t num, uint8_t len);
```
发送带 `0x` 前缀的十六进制数。

### 4.3 格式化打印

#### Soft_UART_Printf
```c
void Soft_UART_Printf(const char* fmt, ...);
```

**支持格式**:

| 格式 | 说明 | 示例 |
|------|------|------|
| `%d` | 有符号十进制 | `%d` → `-123` |
| `%u` | 无符号十进制 | `%u` → `456` |
| `%x` | 小写十六进制 | `%x` → `deadbeef` |
| `%X` | 大写十六进制 | `%X` → `DEADBEEF` |
| `%c` | 字符 | `%c` → `A` |
| `%s` | 字符串 | `%s` → `Hello` |
| `%%` | 转义百分号 | `%%` → `%` |

**注意**: 不支持浮点数、宽度控制、精度控制。

### 4.4 接收辅助

#### Soft_UART_Available
```c
uint8_t Soft_UART_Available(void);
```
**返回值**: 接收缓冲区中的字节数。

#### Soft_UART_Flush
```c
void Soft_UART_Flush(void);
```
清空接收缓冲区。

#### Soft_UART_WaitChar
```c
uint8_t Soft_UART_WaitChar(void);
```
**返回值**: 接收到的字节。
**注意**: 阻塞函数，会等待直到接收到数据。

#### Soft_UART_Gets
```c
uint8_t Soft_UART_Gets(char* line, uint8_t maxlen);
```

阻塞读取一行数据，遇到 `\r\n` 或 `\n` 时结束。

| 参数 | 说明 |
|------|------|
| `line` | 行数据存储缓冲区 |
| `maxlen` | 最大读取长度(含结束符) |

**返回值**: 实际读取的字符数(不含结束符)。

## 5. 使用示例

### 5.1 初始化

```c
#include "Soft_uart.h"

int main(void)
{
    HAL_Init();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_TIM6_Init();

    Soft_UART_Init();  // 初始化软件UART

    while (1)
    {
        /* 应用代码 */
    }
}
```

### 5.2 发送数据

```c
uint8_t msg[] = "Hello!\r\n";
Soft_UART_SendBytes(msg, sizeof(msg) - 1);
```

### 5.3 接收并回显

```c
uint8_t ch;
if (Soft_UART_GetChar(&ch))
{
    Soft_UART_SendBytes(&ch, 1);  // 回显
}
```

### 5.4 使用printf

```c
/* 打印字符串 */
Soft_UART_Printf("Hello World!\r\n");

/* 打印数字 */
Soft_UART_Printf("Count: %u\r\n", 12345);
Soft_UART_Printf("Hex: 0x%X\r\n", 0xDEADBEEF);
Soft_UART_Printf("Negative: %d\r\n", -999);

/* 混合打印 */
Soft_UART_Printf("Name: %s, Age: %u\r\n", "Tom", 25);
Soft_UART_Printf("Char: %c, Hex: 0x%02X\r\n", 'A', 0x41);
```

### 5.5 阻塞读取一行

```c
char line[64];
Soft_UART_Printf("Please enter your name:\r\n");
Soft_UART_Gets(line, sizeof(line));
Soft_UART_Printf("Hello, %s!\r\n", line);
```

## 6. 缓冲区说明

### 发送缓冲区 (TX_BUFFER_SIZE = 256)

- 存储待发送的数据
- 发送完成后自动清空
- 多字节发送时自动连续发送

### 接收缓冲区 (RX_BUFFER_SIZE = 256)

- 存储已接收的字节
- FIFO队列模式
- 溢出时丢弃最旧数据

## 7. 中断处理

### TIM6中断 (HAL_TIM_PeriodElapsedCallback)

- 52us触发一次
- 处理发送位时序
- 处理接收位采样
- 无任务时自动关闭定时器

### EXTI中断 (HAL_GPIO_EXTI_Callback)

- PD2下降沿触发
- 检测UART起始位
- 启动定时器(如果未运行)

## 8. 注意事项

1. **波特率精度**: 依赖于系统时钟精度
2. **中断优先级**: 确保TIM6和EXTI中断优先级合适
3. **临界区**: 发送/接收函数使用`__disable_irq()`保护共享变量
4. **时序要求**: 中断处理时间需小于52us
5. **半双工限制**: 不支持同时发送和接收

## 9. 文件结构

```
src/Com/
├── Soft_uart.c      # 实现文件
└── Header/
    └── Soft_uart.h   # 头文件
```

## 10. 调试建议

1. **示波器观察**: 测量PD3(TX)引脚波形
2. **LED指示**: LED闪烁表示程序运行正常
3. **逐步测试**: 先测试发送，再测试接收
4. **串口助手**: 使用串口调试助手发送数据测试回显

## 11. 扩展建议

- 增加奇偶校验位
- 支持可配置波特率
- 添加DMA传输支持
- 实现流控制

## 12. 版本历史

| 版本 | 日期 | 说明 |
|------|------|------|
| v1.0 | 2024 | 初始版本：基础发送/接收功能 |
| v1.1 | 2026 | 添加printf、数字打印、接收辅助函数 |

---

*文档生成时间: 2026*
