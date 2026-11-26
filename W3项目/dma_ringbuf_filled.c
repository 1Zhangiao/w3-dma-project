/* =============================================================
 *  W3 周末小项目 · Step1 已填答案版（F1~F8 全部填好，可直接编译）
 *
 *  这份是填好八个空的完整版本，编译运行三个测试应全 PASS。
 *  原创填空练习版见 dma_ringbuf_fill.c；参考版见 dma_ringbuf_skeleton.c。
 *
 *  编译：gcc -Wall dma_ringbuf_filled.c -o fill && ./fill
 * ============================================================= */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

/* ---------- 环形缓冲：牺牲一格版（SPSC 单生产者单消费者） ----------
 * 空：head == tail
 * 满：(tail + 1) % SIZE == head   → 最多存 SIZE-1 个
 * 单生产者单消费者无需关中断（写只改 tail，读只改 head）——呼应 Day7 作业
 */
#define RB_SIZE 64
typedef struct {
    uint8_t  buf[RB_SIZE];
    uint16_t head;   /* 读位置：消费者改 */
    uint16_t tail;   /* 写位置：生产者改 */
} RingBuf;

static void rb_init(RingBuf *rb) {
    rb->head = rb->tail = 0;
}

/* 写1字节：成功 1，满 0 */
static int rb_put(RingBuf *rb, uint8_t b) {
    if ((rb->tail + 1) % RB_SIZE == rb->head) return 0;  /* (F1) 满的条件：tail 的下一个追上 head */
    rb->buf[rb->tail] = b;
    rb->tail = (rb->tail + 1) % RB_SIZE;   /* (F3)(F4) tail 前移 + 回绕模数 */
    return 1;
}

/* 读1字节：成功 1，空 0 */
static int rb_get(RingBuf *rb, uint8_t *out) {
    if (rb->head == rb->tail) return 0;                   /* (F2) 空的条件 */
    *out = rb->buf[rb->head];
    rb->head = (rb->head + 1) % RB_SIZE;
    return 1;
}

/* ---------- CRC8：poly=0x07, init=0x00，覆盖 LEN+TYPE+PAYLOAD ---------- */
static uint8_t crc8(const uint8_t *d, uint16_t n) {
    uint8_t c = 0;
    for (uint16_t i = 0; i < n; i++) {
        c ^= d[i];
        for (uint8_t j = 0; j < 8; j++)
            c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x07) : (uint8_t)(c << 1);  /* (F5)(F6) 最高位判断 + 多项式 */
    }
    return c;
}

/* ---------- 帧解析状态机（和 frame_rx.c 对称：收传感器帧 TYPE=0x01 LEN=6） ---------- */
typedef struct {
    uint8_t state;          /* 0..7 */
    uint8_t len, type, idx, crc;
    uint8_t data[8];
    uint32_t goodFrames;    /* 成功帧计数 */
    uint32_t badCrc;        /* CRC 失败计数 */
} Parser;

static void parser_init(Parser *p) { memset(p, 0, sizeof(*p)); }

/* 组一帧：AA 55 06 01 [temp humi luxH luxL mqH mqL] CRC 0D 0A */
static void build_frame(uint8_t *f, int8_t temp, uint8_t humi,
                        uint16_t lux, uint16_t mq) {
    f[0]=0xAA; f[1]=0x55; f[2]=0x06; f[3]=0x01;
    f[4]=(uint8_t)temp; f[5]=humi;
    f[6]=(uint8_t)(lux>>8); f[7]=(uint8_t)lux;
    f[8]=(uint8_t)(mq>>8);  f[9]=(uint8_t)mq;
    f[10]=crc8(&f[2], 8);   /* LEN+TYPE+6字节payload = 8字节 */
    f[11]=0x0D; f[12]=0x0A;
}

/* 喂1字节给状态机 */
static void feed_byte(Parser *p, uint8_t b) {
    switch (p->state) {
    case 0: p->state = (b == 0xAA) ? 1 : 0; break;
    case 1: p->state = (b == 0x55) ? 2 : 0; break;
    case 2:
        if (b == 0 || b > sizeof(p->data)) { p->state = 0; break; }
        p->len = b; p->idx = 0; p->state = 3; break;
    case 3:
        p->type = b;
        p->state = (b == 0x01) ? 4 : 0;   /* (F7) 只认哪种 TYPE？ */
        break;
    case 4:
        p->data[p->idx++] = b;
        if (p->idx >= p->len) p->state = 5;
        break;
    case 5:
        p->crc = b; p->state = 6; break;
    case 6:
        p->state = (b == 0x0D) ? 7 : 0; break;
    case 7:
        if (b == 0x0A) {
            uint8_t tmp[8];
            tmp[0]=p->len; tmp[1]=p->type;
            memcpy(&tmp[2], p->data, p->len);
            if (crc8(tmp, p->len + 2) == p->crc) p->goodFrames++;  /* (F8) 比较运算符 */
            else p->badCrc++;
        }
        p->state = 0; break;
    default: p->state = 0; break;
    }
}

/* ============ 测试 ============ */
int main(void) {
    RingBuf rb;
    Parser  p;
    uint8_t f[13], b;
    int i, j, pushed, ok1, ok2, ok3;

    /* --- 测试1：连续 100 帧，生产+消费，不丢不粘 --- */
    rb_init(&rb); parser_init(&p);
    for (i = 0; i < 100; i++) {
        build_frame(f, (int8_t)(i - 50), (uint8_t)(i & 0x7F),
                    (uint16_t)(i * 10), (uint16_t)(i * 3));
        for (j = 0; j < 13; j++) {
            while (!rb_put(&rb, f[j])) {          /* 满就等消费者取 */
                if (rb_get(&rb, &b)) feed_byte(&p, b);
            }
        }
        while (rb_get(&rb, &b)) feed_byte(&p, b);  /* 主循环 drained */
    }
    ok1 = (p.goodFrames == 100 && p.badCrc == 0);
    printf("测试1 100帧不丢不粘: good=%u bad=%u  %s\n",
           p.goodFrames, p.badCrc, ok1 ? "PASS" : "FAIL");

    /* --- 测试2：环形回绕。故意让 tail 绕回 0，验证索引不越界 --- */
    rb_init(&rb); parser_init(&p);
    pushed = 0;
    for (i = 0; i < 500; i++) {                    /* 灌 500 帧，远超 RB_SIZE */
        build_frame(f, 25, 60, 100, 300);
        for (j = 0; j < 13; j++) {
            while (!rb_put(&rb, f[j])) {
                if (rb_get(&rb, &b)) feed_byte(&p, b);
            }
        }
        /* 故意不每次都 drain：攒够几帧再一次取，制造缓冲里有多帧 + 回绕 */
        if (i % 3 == 0) {
            while (rb_get(&rb, &b)) feed_byte(&p, b);
        }
        pushed++;
    }
    while (rb_get(&rb, &b)) feed_byte(&p, b);
    ok2 = (p.goodFrames == (uint32_t)pushed && p.badCrc == 0);
    printf("测试2 缓冲回绕+攒帧: pushed=%u good=%u bad=%u  %s\n",
           pushed, p.goodFrames, p.badCrc, ok2 ? "PASS" : "FAIL");

    /* --- 测试3：注入坏 CRC 帧，必须被丢弃、不误计为好帧 --- */
    rb_init(&rb); parser_init(&p);
    build_frame(f, 25, 60, 100, 300);
    f[10] ^= 0xFF;                                 /* 故意改坏 CRC */
    for (j = 0; j < 13; j++) rb_put(&rb, f[j]);
    while (rb_get(&rb, &b)) feed_byte(&p, b);
    build_frame(f, 26, 61, 101, 301);              /* 紧跟一帧好的 */
    for (j = 0; j < 13; j++) rb_put(&rb, f[j]);
    while (rb_get(&rb, &b)) feed_byte(&p, b);
    ok3 = (p.goodFrames == 1 && p.badCrc == 1);
    printf("测试3 坏CRC丢弃+恢复: good=%u bad=%u  %s\n",
           p.goodFrames, p.badCrc, ok3 ? "PASS" : "FAIL");

    printf("\n总判定: %s\n", (ok1 && ok2 && ok3) ? "=== 全 PASS ===" : "有 FAIL");
    return (ok1 && ok2 && ok3) ? 0 : 1;
}
