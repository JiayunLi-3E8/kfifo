/*
 * kfifo.c — Linux __kfifo 风格：memcpy 分段处理首尾环绕
 */

#include "kfifo.h"

#include <string.h>

/**
 * is_power_of_two - 判断是否为合法的 2 的幂容量
 * @n:      待检测的无符号整数
 *
 * 返回：若 n >= 2 且为 2 的幂则非 0，否则 0
 */
static int is_power_of_two(unsigned int n) {
    return n >= 2U && (n & (n - 1U)) == 0U;
}

int kfifo_init(struct kfifo* fifo, void* buffer, unsigned int size) {
    if (!fifo || !buffer || !is_power_of_two(size)) return -1;

    fifo->data = (uint8_t*)buffer;
    fifo->mask = size - 1U;
    fifo->in = 0;
    fifo->out = 0;
    return 0;
}

unsigned int kfifo_in(struct kfifo* fifo, const void* src, unsigned int len) {
    const uint8_t* s = (const uint8_t*)src;
    unsigned int size = fifo->mask + 1U;
    unsigned int free_bytes;
    unsigned int off, first;

    if (!len) return 0;

    free_bytes = size - fifo->in + fifo->out;
    if (len > free_bytes) len = free_bytes;
    if (!len) return 0;

    /* 覆盖环区前先“看到”消费者的 out，与内核 kfifo 一致 */
    kfifo_smp_mb();

    off = fifo->in & fifo->mask;
    first = size - off;
    if (first > len) first = len;
    memcpy(fifo->data + off, s, first);
    memcpy(fifo->data, s + first, len - first);

    kfifo_smp_wmb();

    fifo->in += len;
    return len;
}

unsigned int kfifo_out(struct kfifo* fifo, void* dst, unsigned int len) {
    uint8_t* d = (uint8_t*)dst;
    unsigned int size = fifo->mask + 1U;
    unsigned int have;
    unsigned int off, first;

    if (!len) return 0;

    have = fifo->in - fifo->out;
    if (len > have) len = have;
    if (!len) return 0;

    kfifo_smp_rmb();

    off = fifo->out & fifo->mask;
    first = size - off;
    if (first > len) first = len;
    memcpy(d, fifo->data + off, first);
    memcpy(d + first, fifo->data, len - first);

    kfifo_smp_mb_out();

    fifo->out += len;
    return len;
}

unsigned int kfifo_out_peek(struct kfifo* fifo, void* dst, unsigned int len) {
    uint8_t* d = (uint8_t*)dst;
    unsigned int size = fifo->mask + 1U;
    unsigned int have;
    unsigned int off, first;

    if (!len) return 0;

    have = fifo->in - fifo->out;
    if (len > have) len = have;
    if (!len) return 0;

    kfifo_smp_rmb();

    off = fifo->out & fifo->mask;
    first = size - off;
    if (first > len) first = len;
    memcpy(d, fifo->data + off, first);
    memcpy(d + first, fifo->data, len - first);

    return len;
}

unsigned int kfifo_skip_out(struct kfifo* fifo, unsigned int len) {
    unsigned int have;

    if (!len) return 0;

    have = fifo->in - fifo->out;
    if (len > have) len = have;
    if (!len) return 0;

    kfifo_smp_mb_out();
    fifo->out += len;
    return len;
}
