/* =============================================================
 *  验真测试：戳破"三行全 PASS"的自洽假象
 *
 *  这里把三个错误写法和正确写法放一起对比运行。
 *  你会看到错误版在某些测试里"通过"，但一遇到针对性测试就崩。
 *
 *  编译：gcc -Wall verify_trap.c -o vt && ./vt
 * ============================================================= */
#include <stdio.h>
#include <stdint.h>

#define RB_SIZE 64

/* ============ 陷阱1：CRC 自洽 ============ */
/* 错误版：条件恒假，永远不异或 0x07 */
static uint8_t crc8_wrong(const uint8_t *d, uint16_t n) {
    uint8_t c = 0;
    for (uint16_t i = 0; i < n; i++) {
        c ^= d[i];
        for (uint8_t j = 0; j < 8; j++)
            c = ((c >> 8) & 0x01 == 0x10) ? (uint8_t)((c << 1) ^ 0x07) : (uint8_t)(c << 1);
    }
    return c;
}
/* 正确版 */
static uint8_t crc8_right(const uint8_t *d, uint16_t n) {
    uint8_t c = 0;
    for (uint16_t i = 0; i < n; i++) {
        c ^= d[i];
        for (uint8_t j = 0; j < 8; j++)
            c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x07) : (uint8_t)(c << 1);
    }
    return c;
}

/* ============ 陷阱2：满判断漏取模 ============ */
typedef struct { uint8_t buf[RB_SIZE]; uint16_t head, tail; } RB;

/* 错误版：漏 % RB_SIZE */
static int put_wrong(RB *rb, uint8_t b) {
    if ((rb->tail + 1) == rb->head) return 0;
    rb->buf[rb->tail] = b;
    rb->tail = (rb->tail + 1) % RB_SIZE;
    return 1;
}
/* 正确版 */
static int put_right(RB *rb, uint8_t b) {
    if ((rb->tail + 1) % RB_SIZE == rb->head) return 0;
    rb->buf[rb->tail] = b;
    rb->tail = (rb->tail + 1) % RB_SIZE;
    return 1;
}

/* ============ 陷阱3：TYPE 恒真 ============ */
static int type_filter_wrong(uint8_t b, uint8_t *p_type) {
    *p_type = b;
    return (b == *p_type);          /* 恒真 */
}
static int type_filter_right(uint8_t b, uint8_t *p_type) {
    *p_type = b;
    return (b == 0x01);             /* 只认 0x01 */
}

int main(void) {
    uint8_t frame[8] = {0x06,0x01,0x19,0x3C,0x00,0x64,0x01,0x2C};
    uint8_t t;
    RB rb1 = {.head=0,.tail=RB_SIZE-1};   /* tail 卡在边界：下一个该回绕到0 */
    RB rb2 = {.head=0,.tail=RB_SIZE-1};

    printf("=== 陷阱1：CRC 交叉验证（正确值必须 0x32）===\n");
    printf("错误版 crc8 = 0x%02X  %s\n", crc8_wrong(frame,8),
           crc8_wrong(frame,8)==0x32 ? "PASS(不可能)" : "← 错！但组帧/校验都用它就能自洽骗过测试");
    printf("正确版 crc8 = 0x%02X  %s\n", crc8_right(frame,8),
           crc8_right(frame,8)==0x32 ? "PASS" : "FAIL");

    printf("\n=== 陷阱2：tail 在 63、head=0 时，满判断应生效（写第64个应失败）===\n");
    printf("错误版 第64个写入返回=%d (期望0=满)  %s\n",
           put_wrong(&rb1,0xAA), put_wrong(&rb1,0xAA)==0 ? "PASS" : "← 错！满判断失效，会越界写");
    printf("正确版 第64个写入返回=%d (期望0=满)  %s\n",
           put_right(&rb2,0xAA), put_right(&rb2,0xAA)==0 ? "PASS" : "FAIL");

    printf("\n=== 陷阱3：喂一个 TYPE=0x02，应被拒绝（返回0）===\n");
    printf("错误版 0x02过滤返回=%d (期望0=拒绝)  %s\n",
           type_filter_wrong(0x02,&t), type_filter_wrong(0x02,&t)==0 ? "PASS" : "← 错！恒真，非法类型也放行");
    printf("正确版 0x02过滤返回=%d (期望0=拒绝)  %s\n",
           type_filter_right(0x02,&t), type_filter_right(0x02,&t)==0 ? "PASS" : "FAIL");

    return 0;
}
