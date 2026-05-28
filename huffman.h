#ifndef HUFFMAN_H
#define HUFFMAN_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* Windows MinGW 用 MSVCRT 不支持 %llu/%lld, 必须用 %I64u/%I64d */
#ifdef _WIN32
#define FMT_U64 "I64u"
#define FMT_D64 "I64d"
#else
#define FMT_U64 "llu"
#define FMT_D64 "lld"
#endif

/* ====== 数据结构 ====== */

/* 霍夫曼树节点 */
typedef struct HNode {
    unsigned char ch;       /* 叶子节点: 对应的字节值 */
    uint64_t freq;          /* 该字节出现的频率 */
    struct HNode *left;     /* 左子节点 (对应编码位 0) */
    struct HNode *right;    /* 右子节点 (对应编码位 1) */
} HNode;

/* 霍夫曼编码: 用一个 bit 数组 + 长度表示 */
typedef struct {
    unsigned char bits[32]; /* bit 序列, MSB 优先 (一个编码最长 256 bit) */
    int len;                /* 有效 bit 数 */
} HuffmanCode;

/*
 * Canonical Huffman 编码.
 * 与传统霍夫曼不同, 不需要存完整 bit 序列, 只需存 code (低 len 位有效)
 * 和 len. 压缩文件头只需存每个符号的 code_len (1 字节), 共 256 字节.
 *
 * 规则: 等长码连续递增, 短码左移一位变长码前缀.
 * 压缩端和解压端遵守同一规则, 就能从码长唯一重建编码.
 */
typedef struct {
    uint32_t code;  /* bit 序列, MSB 是最高有效位 (bit len-1) */
    int len;        /* 有效 bit 数 (0 表示该字节未出现) */
} CanonCode;

/* 按 bit 写缓冲: 攒够 8 个 bit 再一次写入文件 */
typedef struct {
    unsigned char buf;      /* 当前攒的字节 */
    int count;              /* 已攒 bit 数 (0~7) */
    FILE *fp;               /* 输出文件 */
} BitWriter;

/* 按 bit 读缓冲: 一次读 1 字节, 逐 bit 吐出 */
typedef struct {
    unsigned char buf;      /* 当前读入的字节 */
    int count;              /* 剩余未读 bit 数 (0~8) */
    FILE *fp;               /* 输入文件 */
} BitReader;

/* ====== huffman.c ====== */

/* 统计文件中每个字节的出现次数 (带缓冲 I/O + CRC32) */
void build_freq_table(FILE *fp, uint64_t freq[256], uint32_t *crc32);

/* ---- CRC32 校验 ---- */

/* 初始化 CRC32 查找表 (幂等, 多次调用无副作用) */
void crc32_init(void);

/* 增量更新 CRC32 (用于解压时逐字节校验) */
uint32_t crc32_update_byte(uint32_t crc, unsigned char byte);

/* 完成 CRC32 计算, 返回最终值 */
uint32_t crc32_finalize(uint32_t crc);

/* 根据频率表构建霍夫曼树, 返回根节点 */
HNode *build_huffman_tree(uint64_t freq[256]);

/* 从霍夫曼树生成每个字节的编码表 */
void generate_codes(HNode *root, HuffmanCode codes[256]);

/* ---- Canonical Huffman ---- */

/* 从霍夫曼树提取每个字节的码长 (0 = 该字节未出现) */
void get_code_lengths(HNode *root, uint8_t lengths[256]);

/* 从码长表按 Canonical 规则生成编码 (压缩端用) */
void build_canonical_codes(const uint8_t lengths[256], CanonCode codes[256]);

/* 从 Canonical 编码表重建霍夫曼树 (解压端用) */
HNode *build_tree_from_codes(const CanonCode codes[256]);

/* 递归释放霍夫曼树 */
void free_tree(HNode *root);

/* ====== bit I/O ====== */

void bw_init(BitWriter *bw, FILE *fp);
void bw_write_bit(BitWriter *bw, int bit);
void bw_write_code(BitWriter *bw, const HuffmanCode *code);
void bw_write_canonical(BitWriter *bw, uint32_t code, int len);
void bw_flush(BitWriter *bw);

void br_init(BitReader *br, FILE *fp);
int  br_read_bit(BitReader *br);  /* 返回 0/1, 文件结束时返回 -1 */

/* ====== compress.c ====== */

/*
 * 压缩单个文件, 以追加方式写入 out 流.
 *   in      - 已打开的输入文件 (二进制读)
 *   filename - 文件名 (存入归档以解压时还原)
 *   out     - 已打开的输出流 (二进制写)
 * 返回 0 成功, -1 失败.
 */
int compress_single(FILE *in, const char *filename, FILE *out);

/*
 * 压缩多个文件到一个归档.
 *   filenames - 文件名数组
 *   count     - 文件个数
 *   out_path  - 输出归档路径
 */
int compress_files(char *filenames[], int count, const char *out_path);

/* ====== decompress.c ====== */

/* 解压归档到指定目录 */
int decompress_archive(const char *archive_path, const char *out_dir);

/* 列出归档内容 (不实际解压) */
int list_archive(const char *archive_path);

/* ====== file_util: 通配符 / 目录遍历 ====== */

/* 通配符匹配: pattern 含 * 和 ?, str 是待匹配文件名. 返回 1=匹配 */
int wildcard_match(const char *pattern, const char *str);

/* 判断路径是否为目录 */
int is_directory(const char *path);

/*
 * 收集命令行参数中的文件.
 * 对每个参数:
 *   - 包含通配符 → 展开
 *   - 是目录     → 递归遍历
 *   - 普通文件   → 直接加入
 * files[] 为输出数组, 最多 max 个, 返回实际文件数 (-1 表示出错).
 * 调用者需逐个 free files[i].
 */
int collect_files(int argc, char *argv[], int start, char *files[], int max);

#endif /* HUFFMAN_H */
