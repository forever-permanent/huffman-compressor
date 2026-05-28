#include "huffman.h"

/*
 * compress.c — Canonical Huffman 压缩
 *
 * 特性: Canonical 码表 + CRC32 校验 + 64KB 缓冲 I/O + 进度条
 *
 * 单文件条目结构:
 * ┌──────────────────────────────────┐
 * │ 文件名长度        (uint16_t)     │  2 字节
 * │ 文件名            (变长)         │  N 字节
 * │ 原始文件大小      (uint64_t)     │  8 字节
 * │ CRC32             (uint32_t)     │  4 字节
 * │ 码长表            (256×uint8_t)  │  256 字节
 * │ 压缩数据大小      (uint64_t)     │  8 字节
 * │ 压缩数据          (变长, 按 bit) │  M 字节
 * └──────────────────────────────────┘
 */

int compress_single(FILE *in, const char *filename, FILE *out) {
    /* ---- 第 1 步: 统计频率 + CRC32 ---- */
    uint64_t freq[256];
    uint32_t crc32;
    build_freq_table(in, freq, &crc32);

    uint64_t original_size = 0;
    for (int i = 0; i < 256; i++)
        original_size += freq[i];

    /* ---- 第 2 步: 建树 → 码长 → Canonical 编码 ---- */
    HNode *root = build_huffman_tree(freq);

    uint8_t lengths[256];
    get_code_lengths(root, lengths);

    CanonCode codes[256];
    build_canonical_codes(lengths, codes);

    /* ---- 第 3 步: 写入元数据 ---- */
    uint16_t fname_len = (uint16_t)strlen(filename);
    fwrite(&fname_len, sizeof(uint16_t), 1, out);
    fwrite(filename, 1, fname_len, out);
    fwrite(&original_size, sizeof(uint64_t), 1, out);
    fwrite(&crc32, sizeof(uint32_t), 1, out);
    fwrite(lengths, sizeof(uint8_t), 256, out);

    long size_pos = ftell(out);
    uint64_t compressed_size = 0;
    fwrite(&compressed_size, sizeof(uint64_t), 1, out);

    /* ---- 第 4 步: 编码 (带进度条) ---- */
    BitWriter bw;
    bw_init(&bw, out);
    long data_start = ftell(out);

    /* 大于 64KB 的文件才显示进度条 (小文件一闪而过没意义) */
    int show_progress = (original_size > 65536);

    if (original_size > 0 && root != NULL) {
        unsigned char buf[65536];
        size_t n;
        uint64_t done = 0;
        int last_pct = -1;

        if (show_progress)
            fprintf(stdout, "  %-40s [", filename);

        while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
            for (size_t i = 0; i < n; i++) {
                CanonCode *c = &codes[buf[i]];
                bw_write_canonical(&bw, c->code, c->len);
            }
            done += n;

            if (show_progress) {
                int pct = (int)(done * 100 / original_size);
                if (pct != last_pct) {
                    last_pct = pct;
                    /* \r 回到行首, 重绘进度条 */
                    fprintf(stdout, "\r  %-40s [", filename);
                    int bars = pct / 5;  /* 20 格 = 100% */
                    for (int b = 0; b < 20; b++)
                        fputc(b < bars ? '#' : ' ', stderr);
                    fprintf(stdout, "] %3d%%", pct);
                    fflush(stderr);
                }
            }
        }

        if (show_progress) {
            /* 完成: 满格 + 换行 */
            fprintf(stdout, "\r  %-40s [####################] 100%%\n",
                    filename);
        }
    }
    bw_flush(&bw);

    /* ---- 第 5 步: 回填压缩大小 ---- */
    long data_end = ftell(out);
    compressed_size = (uint64_t)(data_end - data_start);
    fseek(out, size_pos, SEEK_SET);
    fwrite(&compressed_size, sizeof(uint64_t), 1, out);
    fseek(out, data_end, SEEK_SET);

    free_tree(root);
    return 0;
}

/*
 * 归档结构:
 * ┌──────────────────────────┐
 * │ Magic "HUFC"  (4 字节)  │
 * │ 文件数量      (uint16_t) │
 * │ 文件1 元数据 + 压缩数据  │
 * │ 文件2 ...                 │
 * └──────────────────────────┘
 */
int compress_files(char *filenames[], int count, const char *out_path) {
    FILE *out = fopen(out_path, "wb");
    if (!out) {
        fprintf(stdout, "错误: 无法创建输出文件 '%s'\n", out_path);
        return -1;
    }

    fwrite("HUFC", 1, 4, out);

    uint16_t fcount = (uint16_t)count;
    fwrite(&fcount, sizeof(uint16_t), 1, out);

    for (int i = 0; i < count; i++) {
        FILE *in = fopen(filenames[i], "rb");
        if (!in) {
            fprintf(stdout, "错误: 无法打开输入文件 '%s'\n", filenames[i]);
            fclose(out);
            return -1;
        }
        if (compress_single(in, filenames[i], out) != 0) {
            fclose(in); fclose(out);
            return -1;
        }
        fclose(in);
    }

    fclose(out);
    printf("完成! 共压缩 %d 个文件 -> %s\n", count, out_path);
    return 0;
}
