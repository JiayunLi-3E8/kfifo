/*
 * kfifo.h — 字节流 FIFO，语义与布局对齐 Linux 内核 __kfifo
 *
 * 后备缓冲区长度必须为 2 的幂（2 .. 2^31）。@in、@out 单调递增，
 * 环上实际下标为 (index & mask)。
 *
 * 线程安全：若仅生产者写 @in、仅消费者写 @out（典型的单生产者单消费者），
 * 可不加锁；否则需外部互斥，或在弱序 CPU 上按需重定义下方屏障宏。
 */

#ifndef MISC_KFIFO_H
#define MISC_KFIFO_H

#include <stddef.h>
#include <stdint.h>

struct kfifo {
    uint32_t in;   /* 生产者序列号 */
    uint32_t out;  /* 消费者序列号；不变式：in - out <= mask + 1 */
    uint32_t mask; /* size - 1，size 为 2 的幂 */
    uint8_t* data;
};

/*
 * 内存序（若需定制，请在包含本头文件之前重定义这些宏）：
 *
 *   kfifo_smp_mb()     — 生产者入队：在观察到 @out 之后、向环写数据之前，全屏障
 *   kfifo_smp_wmb()    — 生产者入队：数据写入完毕、发布 @in 之前，写屏障
 *   kfifo_smp_rmb()    — 消费者出队/peek：读负载之前，读屏障
 *   kfifo_smp_mb_out() — 消费者推进 @out 之前，全屏障
 */
#ifndef kfifo_smp_mb
#if defined(__GNUC__)
#define kfifo_smp_mb() __asm__ __volatile__("" ::: "memory")
#else
#define kfifo_smp_mb() \
    do {               \
    } while (0)
#endif
#endif

#ifndef kfifo_smp_wmb
#define kfifo_smp_wmb() kfifo_smp_mb()
#endif

#ifndef kfifo_smp_rmb
#define kfifo_smp_rmb() kfifo_smp_mb()
#endif

#ifndef kfifo_smp_mb_out
#define kfifo_smp_mb_out() kfifo_smp_mb()
#endif

/**
 * kfifo_init - 绑定调用方预分配的缓冲区
 * @fifo:   FIFO 对象
 * @buffer: 存储区，在 FIFO 使用期内必须保持有效
 * @size:   字节长度，须为 2 的幂且 >= 2
 *
 * 返回：成功 0，@size 非法时 -1
 */
int kfifo_init(struct kfifo* fifo, void* buffer, unsigned int size);

/**
 * kfifo_reset - 清空 FIFO（与并发读写并存时不安全）
 * @fifo:   FIFO 对象
 *
 * 返回：无
 */
static inline void kfifo_reset(struct kfifo* fifo) {
    fifo->in = fifo->out = 0;
}

/**
 * kfifo_size - 查询环缓冲区总容量
 * @fifo:   FIFO 对象
 *
 * 返回：容量，字节数（等于 mask + 1）
 */
static inline uint32_t kfifo_size(const struct kfifo* fifo) {
    return fifo->mask + 1U;
}

/**
 * kfifo_len - 查询当前已占用长度
 * @fifo:   FIFO 对象
 *
 * 返回：已入队且尚未出队的字节数
 */
static inline uint32_t kfifo_len(const struct kfifo* fifo) {
    return fifo->in - fifo->out;
}

/**
 * kfifo_avail - 查询剩余可写空间
 * @fifo:   FIFO 对象
 *
 * 返回：还可写入的字节数
 */
static inline uint32_t kfifo_avail(const struct kfifo* fifo) {
    return kfifo_size(fifo) - (fifo->in - fifo->out);
}

/**
 * kfifo_is_empty - 判断是否为空
 * @fifo:   FIFO 对象
 *
 * 返回：若为空则非 0，否则 0
 */
static inline int kfifo_is_empty(const struct kfifo* fifo) {
    return fifo->in == fifo->out;
}

/**
 * kfifo_is_full - 判断是否已满
 * @fifo:   FIFO 对象
 *
 * 返回：若已满则非 0，否则 0
 */
static inline int kfifo_is_full(const struct kfifo* fifo) {
    return kfifo_len(fifo) >= kfifo_size(fifo);
}

/**
 * kfifo_in - 从用户缓冲区入队数据
 * @fifo:   FIFO 对象
 * @src:    源缓冲区
 * @len:    希望写入的字节数
 *
 * 返回：实际拷贝的字节数（将满时可能小于 @len）
 */
unsigned int kfifo_in(struct kfifo* fifo, const void* src, unsigned int len);

/**
 * kfifo_out - 出队数据到用户缓冲区
 * @fifo:   FIFO 对象
 * @dst:    目标缓冲区
 * @len:    希望读出的字节数
 *
 * 返回：实际拷贝的字节数
 */
unsigned int kfifo_out(struct kfifo* fifo, void* dst, unsigned int len);

/**
 * kfifo_out_peek - 窥视队首数据但不消费
 * @fifo:   FIFO 对象
 * @dst:    目标缓冲区
 * @len:    希望窥视的字节数
 *
 * 返回：实际拷贝的字节数；不推进 @out
 */
unsigned int kfifo_out_peek(struct kfifo* fifo, void* dst, unsigned int len);

/**
 * kfifo_skip_out - 丢弃队首数据且不拷贝到用户区
 * @fifo:   FIFO 对象
 * @len:    希望丢弃的字节数
 *
 * 返回：实际跳过的字节数
 */
unsigned int kfifo_skip_out(struct kfifo* fifo, unsigned int len);

/**
 * kfifo_put_u8 - 入队单字节
 * @fifo:   FIFO 对象
 * @v:      待写入字节
 *
 * 返回：成功写入为 1，已满为 0
 */
static inline unsigned int kfifo_put_u8(struct kfifo* fifo, uint8_t v) {
    return kfifo_in(fifo, &v, 1U);
}

/**
 * kfifo_get_u8 - 出队单字节
 * @fifo:   FIFO 对象
 * @v:      输出：读到的字节
 *
 * 返回：成功读出为 1，空为 0
 */
static inline unsigned int kfifo_get_u8(struct kfifo* fifo, uint8_t* v) {
    return kfifo_out(fifo, v, 1U);
}

#endif /* MISC_KFIFO_H */
