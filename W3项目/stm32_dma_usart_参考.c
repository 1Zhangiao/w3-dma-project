/* =============================================================
 *  W3 周末小项目 · Step2 参考：STM32 HAL 串口 DMA 接收（真机骨架）
 *
 *  对照 Step1 的 PC 模拟：
 *    PC 的"生产者 rb_put"  →  真机的 DMA + IDLE 中断
 *    PC 的"消费者 rb_get"  →  真机的主循环 While 取帧
 *
 *  核心优化（对比 frame_rx.c 的单字节中断）：
 *    旧：HAL_UART_Receive_IT(...,1) —— 每1字节进1次中断，收13字节帧=13次中断
 *    新：DMA 收一整帧 + IDLE 中断   —— 一帧只进1次中断，CPU 解放
 *
 *  ★ 这是"环形缓冲"的另一种用法：DMA 直接把整帧搬进 frameBuf，
 *    IDLE 中断里把一帧长度写入环形缓冲，主循环取帧解析。
 *    这里演示"DMA 接收 + IDLE 帧完成"最经典的写法。
 * ============================================================= */
#include "main.h"
#include "usart.h"

#define RX_BUF_SIZE 128          /* DMA 接收总缓冲 */
#define RB_SIZE     64           /* 帧队列环形缓冲（存"帧长"或直接存帧） */

/* ---------- DMA 接收缓冲 ---------- */
static uint8_t  dmaRxBuf[RX_BUF_SIZE];   /* DMA 往这里搬 */
static volatile uint16_t rxWritePos = 0; /* DMA 已写到哪（主循环读它算新数据） */

/* ---------- IDLE 中断标志 ---------- */
static volatile uint8_t frameReady = 0;  /* 收到一帧置1，主循环清0 */

/* ============ 初始化：main 里 UART 初始化之后调 ============ */
void UartDMA_Init(void)
{
    /* ① 启动 DMA 循环接收：DMA 自己不停往 dmaRxBuf 搬，不占 CPU */
    HAL_UART_Receive_DMA(&huart1, dmaRxBuf, RX_BUF_SIZE);

    /* ② 使能 IDLE 中断：总线空闲（一帧发完）时进中断 */
    __HAL_UART_ENABLE_IT(&huart1, UART_IT_IDLE);
}

/* ============ IDLE 中断处理（在 stm32f1xx_it.c 的 USART1_IRQHandler 里调） ============
 * 注意：HAL 默认没帮你处理 IDLE，要自己在 IRQHandler 里加：
 *   void USART1_IRQHandler(void) {
 *       HAL_UART_IRQHandler(&huart1);          // HAL 先处理常规中断
 *       UartDMA_IdleHandler();                 // ★加这一句
 *   }
 */
void UartDMA_IdleHandler(void)
{
    if (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_IDLE))
    {
        __HAL_UART_CLEAR_IDLEFLAG(&huart1);      /* ① 清 IDLE 标志（不清会反复进） */

        uint32_t tmp = huart1.Instance->SR;      /* ② 读 SR（HAL 要求：清标志序列） */
        tmp = huart1.Instance->DR;               /*    读 DR 才算完整清除 */
        (void)tmp;

        /* ③ 算这一帧收到几个字节：总长 - DMA 剩余计数 */
        uint16_t remain = __HAL_DMA_GET_COUNTER(huart1.hdmarx);
        uint16_t len = RX_BUF_SIZE - remain;

        /* ④ 一帧到齐，通知主循环（真正解析放主循环，ISR 快进快出——呼应卡9） */
        if (len > 0 && len <= RX_BUF_SIZE) {
            rxWritePos = len;                     /* 记录帧长 */
            frameReady = 1;                       /* 置标志 */
        }

        /* ⑤ 重启 DMA 接收（IDLE 后要重新配置计数，从头收下一帧） */
        HAL_UART_DMAStop(&huart1);
        HAL_UART_Receive_DMA(&huart1, dmaRxBuf, RX_BUF_SIZE);
    }
}

/* ============ 主循环调用：取帧 + 解析 ============ */
void UartDMA_Process(void)
{
    if (frameReady)                              /* 有帧到了 */
    {
        taskENTER_CRITICAL();                    /* 临界区：读帧期间别被中断改缓冲 */
        uint16_t len = rxWritePos;
        uint8_t  frame[RX_BUF_SIZE];
        for (uint16_t i = 0; i < len; i++) frame[i] = dmaRxBuf[i];
        frameReady = 0;
        taskEXIT_CRITICAL();

        /* 这里把 frame 喂给状态机解析（复用 frame_rx.c 的 FrameRX_FeedByte） */
        for (uint16_t i = 0; i < len; i++) {
            /* FrameRX_FeedByte(frame[i]); */     /* 取消注释即可接上你现有解析 */
        }
    }
}

/* =============================================================
 *  ★ 面试要能讲的点（对着代码说）：
 *  1. 为什么 DMA 不占 CPU：数据搬运由 DMA 控制器做，CPU 只配置起止地址
 *  2. 为什么用 IDLE 中断：帧与帧之间有空闲，恰好标志一帧结束，一帧只中断1次
 *  3. 为什么 frameReady 加 volatile：ISR 写、主循环读，防止编译器优化读旧值
 *  4. 为什么进临界区拷贝：读帧时禁止中断改 dmaRxBuf，避免读到半帧
 *  5. ISR 为什么只置标志不解析：快进快出，脏活给主循环（呼应 W1 回调设计）
 *
 *  ★ 注意：这是最简骨架，真实产品要考虑"DMA 循环模式 + 双缓冲"避免
 *    重启 DMA 的间隙漏数据。项目 Step3 会讲这个改进。
 * ============================================================= */
