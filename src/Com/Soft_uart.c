/**
 * @file    Soft_uart.c
 * @brief   软件UART实现模块
 * @details 使用TIM6定时器和GPIO模拟UART通信，支持9600波特率
 * @author  STM32F407VG
 * @date    2024
 */

#include "Soft_uart.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ==================== 波特率定时器参数 ==================== */
/* 半位时间 = 52us @ 84MHz TIM6时钟 */
#define HALF_BIT_TIME_US    52
#define TIM_PRESCALER       83      /* 84MHz/84 = 1MHz (1us/计数) */
#define TIM_PERIOD          51      /* 52us - 1 */

/* ==================== 缓冲区大小 ==================== */
#define TX_BUFFER_SIZE      256     /* 发送缓冲区大小 */
#define RX_BUFFER_SIZE      256     /* 接收缓冲区大小 */
#define PRINTF_BUFFER_SIZE  128     /* printf缓冲区大小 */

/* ==================== TX (Transmit) 发送相关变量 ==================== */
/* 静态全局变量，模块内私有 */
static volatile uint8_t  tx_buffer[TX_BUFFER_SIZE];  /* 发送数据缓冲区 */
static volatile uint8_t  tx_len;                    /* 待发送字节数 */
static volatile uint8_t  tx_index;                  /* 当前发送字节索引 */
static volatile uint8_t  tx_busy;                   /* 发送忙标志：1=正在发送，0=空闲 */
static volatile uint8_t  tx_shift;                  /* 当前发送字节的移位寄存器 */
static volatile uint32_t tx_start_tick;              /* 发送起始时刻的timer_tick */
static volatile uint16_t tx_half_count;              /* 已发送的半位计数 */

/* ==================== RX (Receive) 接收相关变量 ==================== */
static volatile uint8_t  rx_buffer[RX_BUFFER_SIZE];  /* 接收数据缓冲区 */
static volatile uint8_t  rx_len;                     /* 已接收字节数 */
static volatile uint8_t  rx_busy;                    /* 接收忙标志：1=正在接收，0=空闲 */
static volatile uint8_t  rx_pending;                 /* 起始位待处理标志 */
static volatile uint32_t rx_start_tick;              /* 起始位下降沿时刻的timer_tick */
static volatile uint8_t  rx_shift;                  /* 接收移位寄存器 */
static volatile uint8_t  rx_next_sample;             /* 下一个采样点对应的elapsed值 */
static volatile uint8_t  rx_bit_index;               /* 当前接收的数据位索引(0-7) */

/* ==================== 定时器节拍计数器 ==================== */
/**
 * @brief  全局半位计数器
 * @note   由TIM6中断每次递增，用于计算UART位时序
 */
static volatile uint32_t timer_tick = 0;

/* ==================== 内部辅助函数 ==================== */

/**
 * @brief  将数字转换为字符串
 */
static uint8_t uint_to_str(uint32_t num, uint8_t base, char* buf, uint8_t zero_pad)
{
    char tmp[12];
    uint8_t i = 0, j;
    uint8_t len;

    if (num == 0)
    {
        buf[0] = '0';
        buf[1] = '\0';
        return 1;
    }

    while (num > 0)
    {
        uint32_t q = num / base;
        uint32_t r = num - q * base;
        tmp[i++] = (r < 10) ? ('0' + r) : ('A' + r - 10);
        num = q;
    }

    /* 前导零填充 */
    while (i < zero_pad)
    {
        tmp[i++] = '0';
    }

    /* 反转字符串 */
    for (j = 0; j < i; j++)
    {
        buf[j] = tmp[i - 1 - j];
    }
    buf[i] = '\0';
    len = i;

    return len;
}

/* ==================== TIM6中断回调 ==================== */
/**
 * @brief  TIM6周期溢出回调 - UART时序处理核心
 * @param  htim 定时器句柄
 * @retval None
 * @note   定时器每52us触发一次，处理接收和发送的位时序
 */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    UNUSED(htim);

    if (htim->Instance == TIM6)
    {
        timer_tick++;

        /* -------------------- RX (接收) 处理 -------------------- */
        if (rx_pending)
        {
            rx_busy        = 1;
            rx_shift       = 0;
            rx_bit_index   = 0;
            rx_next_sample = 3;          /* 第1个采样点：1.5位后 */
            rx_pending     = 0;
        }

        if (rx_busy)
        {
            uint32_t elapsed = timer_tick - rx_start_tick;

            if (elapsed == rx_next_sample)
            {
                /* 采样接收数据位 */
                if (HAL_GPIO_ReadPin(GPIOD, GPIO_PIN_2) == GPIO_PIN_SET)
                {
                    rx_shift |= (1 << rx_bit_index);
                }
                rx_bit_index++;

                /* 设置下一个采样点（每隔1位采样一次） */
                if (rx_bit_index < 8)
                {
                    rx_next_sample += 2;
                }
                else
                {
                    rx_next_sample = 19; /* 停止位采样点 */
                }

                /* 接收完成：停止位采样 */
                if (elapsed == 19)
                {
                    if (rx_len < RX_BUFFER_SIZE)
                    {
                        rx_buffer[rx_len++] = rx_shift;
                    }
                    rx_busy = 0;
                }
            }
        }

        /* -------------------- TX (发送) 处理 -------------------- */
        if (tx_busy)
        {
            uint32_t elapsed = timer_tick - tx_start_tick;

            while (elapsed >= tx_half_count + 2)
            {
                tx_half_count += 2;
                int bits_done = tx_half_count / 2;   /* 已完成位数（起始位=1） */

                if (bits_done == 1)                   /* 起始位 -> 数据位0 */
                {
                    uint8_t bit = (tx_shift >> 0) & 1;
                    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_3, bit ? GPIO_PIN_SET : GPIO_PIN_RESET);
                }
                else if (bits_done >= 2 && bits_done <= 8) /* 数据位1~7 */
                {
                    uint8_t bit = (tx_shift >> (bits_done - 1)) & 1;
                    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_3, bit ? GPIO_PIN_SET : GPIO_PIN_RESET);
                }
                else if (bits_done == 9)               /* 数据位7 -> 停止位 */
                {
                    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_3, GPIO_PIN_SET);
                }
                else if (bits_done == 10)              /* 停止位结束 */
                {
                    tx_index++;
                    if (tx_index < tx_len)              /* 继续发送下一字节 */
                    {
                        tx_shift = tx_buffer[tx_index];
                        tx_start_tick = timer_tick;
                        tx_half_count = 0;
                        HAL_GPIO_WritePin(GPIOD, GPIO_PIN_3, GPIO_PIN_RESET); /* 起始位=0 */
                        break;
                    }
                    else                                /* 发送完成 */
                    {
                        tx_busy = 0;
                        HAL_GPIO_WritePin(GPIOD, GPIO_PIN_3, GPIO_PIN_SET);   /* 空闲=1 */
                        break;
                    }
                }
            }
        }

        /* 无任务时关闭定时器以节省功耗 */
        if (!tx_busy && !rx_busy && !rx_pending)
        {
            HAL_TIM_Base_Stop_IT(&htim6);
        }
    }
}

/* ==================== GPIO中断回调 ==================== */
/**
 * @brief  GPIO外部中断回调 - 起始位检测
 * @param  GPIO_Pin 引脚编号
 * @retval None
 * @note   PD2下降沿触发，启动接收流程
 */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == GPIO_PIN_2) /* PD2触发 */
    {
        if (!rx_busy)
        {
            rx_pending = 1;
            rx_start_tick = timer_tick;

            /* 定时器未运行时立即启动 */
            if (HAL_TIM_Base_GetState(&htim6) == HAL_TIM_STATE_READY)
            {
                HAL_TIM_Base_Start_IT(&htim6);
            }
        }
    }
}

/* ==================== 基础发送/接收函数 ==================== */
/**
 * @brief  软件UART初始化
 * @retval None
 * @note   复用CubeMX生成的TIM/GPIO/EXTI配置
 */
void Soft_UART_Init(void)
{
    /* TX引脚(PB3)初始化为高电平(空闲状态) */
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_3, GPIO_PIN_SET);

    /* 关闭TIM6(无任务时默认关闭以节省功耗) */
    HAL_TIM_Base_Stop_IT(&htim6);
}

/**
 * @brief  发送字节数据(阻塞)
 * @param  data 数据指针
 * @param  len  数据长度
 * @retval None
 * @note   阻塞等待前一次发送完成后发送新数据
 */
void Soft_UART_SendBytes(uint8_t* data, uint8_t len)
{
    /* 等待前一次发送完成 */
    while (tx_busy);

    __disable_irq();
    for (int i = 0; i < len; i++)
    {
        tx_buffer[i] = data[i];
    }
    tx_len        = len;
    tx_index      = 0;
    tx_shift      = tx_buffer[0];
    tx_busy       = 1;
    tx_half_count = 0;
    tx_start_tick = timer_tick;

    /* 输出起始位(低电平)并启动定时器 */
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_3, GPIO_PIN_RESET);
    HAL_TIM_Base_Start_IT(&htim6);
    __enable_irq();
}

/**
 * @brief  从接收缓冲区读取一个字节(非阻塞)
 * @param  ch  读取的字符存储地址
 * @retval 1: 读取成功, 0: 缓冲区为空
 * @note   非阻塞函数，缓冲区空时立即返回
 */
uint8_t Soft_UART_GetChar(uint8_t* ch)
{
    if (rx_len == 0) return 0;

    __disable_irq();
    *ch = rx_buffer[0];
    /* 队列前移 */
    for (int i = 1; i < rx_len; i++)
    {
        rx_buffer[i - 1] = rx_buffer[i];
    }
    rx_len--;
    __enable_irq();
    return 1;
}

/* ==================== 字符串打印函数 ==================== */
/**
 * @brief  发送字符串
 * @param  str 字符串指针
 * @retval None
 */
void Soft_UART_PrintString(const char* str)
{
    uint8_t len = strlen(str);
    if (len > 0)
    {
        Soft_UART_SendBytes((uint8_t*)str, len);
    }
}

/**
 * @brief  发送字符串并换行
 * @param  str 字符串指针
 * @retval None
 */
void Soft_UART_Println(const char* str)
{
    Soft_UART_PrintString(str);
    Soft_UART_PrintString("\r\n");
}

/**
 * @brief  发送字符
 * @param  ch 字符
 * @retval None
 */
void Soft_UART_PutChar(char ch)
{
    Soft_UART_SendBytes((uint8_t*)&ch, 1);
}

/* ==================== 数字打印函数 ==================== */
/**
 * @brief  发送无符号整数
 * @param  num 数字
 * @retval None
 */
void Soft_UART_PrintUint(uint32_t num)
{
    char buf[12];
    uint_to_str(num, 10, buf, 0);
    Soft_UART_PrintString(buf);
}

/**
 * @brief  发送有符号整数
 * @param  num 数字
 * @retval None
 */
void Soft_UART_PrintInt(int32_t num)
{
    char buf[12];

    if (num < 0)
    {
        Soft_UART_PutChar('-');
        num = -num;
    }
    uint_to_str((uint32_t)num, 10, buf, 0);
    Soft_UART_PrintString(buf);
}

/**
 * @brief  发送十六进制数(无前缀)
 * @param  num  数字
 * @param  len  显示位数(2=8bit, 4=16bit, 8=32bit)
 * @retval None
 */
void Soft_UART_PrintHex(uint32_t num, uint8_t len)
{
    char buf[9];
    uint_to_str(num, 16, buf, len);
    Soft_UART_PrintString(buf);
}

/**
 * @brief  发送带0x前缀的十六进制数
 * @param  num  数字
 * @param  len  显示位数
 * @retval None
 */
void Soft_UART_PrintHexEx(uint32_t num, uint8_t len)
{
    Soft_UART_PrintString("0x");
    Soft_UART_PrintHex(num, len);
}

/* ==================== 格式化打印函数 ==================== */
/**
 * @brief  简易printf实现
 * @param  fmt 格式化字符串
 * @param  ... 可变参数
 * @retval None
 * @note   支持: %d/%u/%x/%X/%c/%s
 *         不支持: 浮点数、宽度控制
 */
void Soft_UART_Printf(const char* fmt, ...)
{
    char buffer[PRINTF_BUFFER_SIZE];
    va_list args;
    uint8_t i = 0, j = 0;
    char tmp[12];

    va_start(args, fmt);

    while (fmt[i] != '\0' && j < PRINTF_BUFFER_SIZE - 1)
    {
        if (fmt[i] != '%')
        {
            buffer[j++] = fmt[i++];
            continue;
        }

        /* 处理转义序列 */
        i++;
        if (i >= strlen(fmt)) break;

        switch (fmt[i])
        {
            case 'd': /* 有符号十进制 */
            case 'u': /* 无符号十进制 */
            {
                uint32_t val = va_arg(args, uint32_t);
                uint8_t len = uint_to_str(val, 10, tmp, 0);
                for (uint8_t k = 0; k < len && j < PRINTF_BUFFER_SIZE - 1; k++)
                {
                    buffer[j++] = tmp[k];
                }
                break;
            }

            case 'x': /* 小写十六进制 */
            case 'X': /* 大写十六进制 */
            {
                uint32_t val = va_arg(args, uint32_t);
                uint8_t len = uint_to_str(val, 16, tmp, 0);
                for (uint8_t k = 0; k < len && j < PRINTF_BUFFER_SIZE - 1; k++)
                {
                    buffer[j++] = tmp[k];
                }
                break;
            }

            case 'c': /* 字符 */
            {
                char c = (char)va_arg(args, int);
                buffer[j++] = c;
                break;
            }

            case 's': /* 字符串 */
            {
                char* s = va_arg(args, char*);
                uint8_t len = strlen(s);
                for (uint8_t k = 0; k < len && j < PRINTF_BUFFER_SIZE - 1; k++)
                {
                    buffer[j++] = s[k];
                }
                break;
            }

            case '%': /* 转义% */
            {
                buffer[j++] = '%';
                break;
            }

            default: /* 忽略其他格式说明符 */
                break;
        }
        i++;
    }

    va_end(args);
    buffer[j] = '\0';

    Soft_UART_SendBytes((uint8_t*)buffer, j);
}

/* ==================== 接收辅助函数 ==================== */
/**
 * @brief  获取接收缓冲区中的数据长度
 * @retval 缓冲区中的字节数
 */
uint8_t Soft_UART_Available(void)
{
    return rx_len;
}

/**
 * @brief  清空接收缓冲区
 * @retval None
 */
void Soft_UART_Flush(void)
{
    __disable_irq();
    rx_len = 0;
    __enable_irq();
}

/**
 * @brief  等待接收一个字节(阻塞)
 * @retval 接收到的字节
 * @note   阻塞直到接收到数据
 */
uint8_t Soft_UART_WaitChar(void)
{
    uint8_t ch;
    while (!Soft_UART_GetChar(&ch));
    return ch;
}

/**
 * @brief  读取一行数据(阻塞,带回车换行检测)
 * @param  line   行数据存储缓冲区
 * @param  maxlen 最大读取长度(含结束符)
 * @retval 实际读取的字符数
 * @note   遇到\r\n或\n时结束
 */
uint8_t Soft_UART_Gets(char* line, uint8_t maxlen)
{
    uint8_t count = 0;
    uint8_t ch;

    if (maxlen < 2) return 0;

    while (count < maxlen - 1)
    {
        ch = Soft_UART_WaitChar();
        Soft_UART_PutChar(ch); /* 回显 */

        if (ch == '\r')
        {
            /* 检测\r\n组合 */
            if (Soft_UART_Available() > 0)
            {
                uint8_t next;
                if (Soft_UART_GetChar(&next) && next == '\n')
                {
                    Soft_UART_PutChar(next);
                }
                else
                {
                    /* 将取出的字符放回缓冲区 */
                    __disable_irq();
                    if (rx_len < RX_BUFFER_SIZE)
                    {
                        rx_buffer[rx_len++] = next;
                    }
                    __enable_irq();
                }
            }
            break;
        }
        else if (ch == '\n')
        {
            break;
        }

        line[count++] = ch;
    }

    line[count] = '\0';
    return count;
}
