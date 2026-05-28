#include "huffman.h"

#ifdef _WIN32
#include <direct.h>
static int make_dir(const char *path) { return _mkdir(path); }
#else
#include <sys/stat.h>
static int make_dir(const char *path) { return mkdir(path, 0755); }
#endif

/*
 * decompress.c — 解压 .huf 归档
 *
 * 支持两种魔数:
 *   "HUFC" — Canonical 格式 (码长表 256 字节, 新版)
 *   "HUFF" — 传统格式    (频率表 2048 字节, 旧版, 兼容)
 *
 * Canonical 解压流程:
 *  1. 校验魔数
 *  2. 读文件数量
 *  3. 对每个文件: 读文件名 → 原始大小 → 码长表 → 压缩数据大小
 *  4. 从码长表恢复 Canonical 编码 → 重建霍夫曼树
 *  5. 逐 bit 解码写入
 */

int decompress_archive(const char *archive_path, const char *out_dir) {
    FILE *in = fopen(archive_path, "rb");
    if (!in) {
        fprintf(stderr, "错误: 无法打开归档 '%s'\n", archive_path);
        return -1;
    }

    /* ---- 读取并校验魔数 ---- */
    char magic[4];
    if (fread(magic, 1, 4, in) != 4) {
        fprintf(stderr, "错误: '%s' 不是有效的 .huf 归档\n", archive_path);
        fclose(in);
        return -1;
    }

    int is_canonical;
    if (memcmp(magic, "HUFC", 4) == 0) {
        is_canonical = 1;
    } else if (memcmp(magic, "HUFF", 4) == 0) {
        is_canonical = 0;
    } else {
        fprintf(stderr, "错误: '%s' 魔数不匹配 (%.4s)\n", archive_path, magic);
        fclose(in);
        return -1;
    }

    /* ---- 读取文件数量 ---- */
    uint16_t file_count;
    if (fread(&file_count, sizeof(uint16_t), 1, in) != 1) {
        fprintf(stderr, "错误: 读取文件数量失败\n");
        fclose(in);
        return -1;
    }
    printf("归档包含 %u 个文件 (格式: %s)\n", file_count,
           is_canonical ? "Canonical" : "传统");

    make_dir(out_dir);

    /* ---- 逐个解压 ---- */
    for (uint16_t i = 0; i < file_count; i++) {
        /* 读文件名 */
        uint16_t fname_len;
        if (fread(&fname_len, sizeof(uint16_t), 1, in) != 1) {
            fprintf(stderr, "错误: 读取文件名长度失败\n");
            fclose(in); return -1;
        }
        char *filename = (char *)malloc(fname_len + 1);
        if (!filename || fread(filename, 1, fname_len, in) != fname_len) {
            fprintf(stderr, "错误: 读取文件名失败\n");
            free(filename); fclose(in); return -1;
        }
        filename[fname_len] = '\0';

        /* 读原始大小 */
        uint64_t original_size;
        if (fread(&original_size, sizeof(uint64_t), 1, in) != 1) {
            fprintf(stderr, "错误: 读取原始大小失败\n");
            free(filename); fclose(in); return -1;
        }

        /* 读 CRC32 (仅 Canonical 格式有) */
        uint32_t stored_crc = 0;
        int has_crc = 0;
        if (is_canonical) {
            if (fread(&stored_crc, sizeof(uint32_t), 1, in) == 1)
                has_crc = 1;
        }

        /* 读码长表 / 频率表 */
        HNode *root;
        if (is_canonical) {
            /* Canonical: 读码长表 (256 B), 重建编码 → 建树 */
            uint8_t lengths[256];
            if (fread(lengths, sizeof(uint8_t), 256, in) != 256) {
                fprintf(stderr, "错误: 读取码长表失败\n");
                free(filename); fclose(in); return -1;
            }
            CanonCode codes[256];
            build_canonical_codes(lengths, codes);
            root = build_tree_from_codes(codes);
        } else {
            /* 传统: 读频率表 (2048 B), 重建霍夫曼树 */
            uint64_t freq[256];
            if (fread(freq, sizeof(uint64_t), 256, in) != 256) {
                fprintf(stderr, "错误: 读取频率表失败\n");
                free(filename); fclose(in); return -1;
            }
            root = build_huffman_tree(freq);
        }

        /* 读压缩数据大小 */
        uint64_t compressed_size;
        if (fread(&compressed_size, sizeof(uint64_t), 1, in) != 1) {
            fprintf(stderr, "错误: 读取压缩数据大小失败\n");
            free(filename); free_tree(root); fclose(in); return -1;
        }

        /* 创建输出文件 (含嵌套目录) */
        char out_path[1024];
        snprintf(out_path, sizeof(out_path), "%s/%s", out_dir, filename);

        /* 递归创建父目录 */
        for (char *p = out_path + strlen(out_dir) + 1; *p; p++) {
            if (*p == '/' || *p == '\\') {
                char saved = *p;
                *p = '\0';
                make_dir(out_path);
                *p = saved;
            }
        }

        FILE *out = fopen(out_path, "wb");
        if (!out) {
            fprintf(stderr, "错误: 无法创建输出文件 '%s'\n", out_path);
            free(filename); free_tree(root); fclose(in); return -1;
        }

        printf("解压中: %s (%" FMT_U64 " 字节)\n", filename, original_size);

        /* ---- 解码 ---- */
        long decode_pos = ftell(in);

        crc32_init();
        uint32_t computed_crc = 0xFFFFFFFF;

        if (original_size > 0 && compressed_size > 0 && root != NULL) {
            if (root->left == NULL && root->right == NULL) {
                /* 单字符: 直接循环输出, 不走 BitReader */
                for (uint64_t j = 0; j < original_size; j++) {
                    computed_crc = crc32_update_byte(computed_crc, root->ch);
                    fputc(root->ch, out);
                }
            } else {
                BitReader br;
                br_init(&br, in);
                HNode *cur = root;
                uint64_t decoded = 0;

                while (decoded < original_size) {
                    int bit = br_read_bit(&br);
                    if (bit < 0) {
                        fprintf(stderr,
                                "警告: 压缩数据意外结束 "
                                "(已解压 %" FMT_U64 " / %" FMT_U64 ")\n",
                                decoded, original_size);
                        break;
                    }
                    cur = bit ? cur->right : cur->left;
                    if (!cur) break;
                    if (cur->left == NULL && cur->right == NULL) {
                        computed_crc = crc32_update_byte(computed_crc,
                                                         cur->ch);
                        fputc(cur->ch, out);
                        decoded++;
                        cur = root;
                    }
                }
            }
        }

        computed_crc ^= 0xFFFFFFFF;

        /* CRC32 校验 */
        if (has_crc && original_size > 0) {
            if (computed_crc == stored_crc)
                printf("  CRC32: 通过 (0x%08X)\n", computed_crc);
            else
                printf("  CRC32: 失败! 存储=0x%08X, 计算=0x%08X\n",
                       stored_crc, computed_crc);
        }

        /* 对齐到下一文件的元数据起点 */
        fseek(in, decode_pos + (long)compressed_size, SEEK_SET);

        fclose(out);
        free(filename);
        free_tree(root);
    }

    fclose(in);
    printf("解压完成! 输出目录: %s\n", out_dir);
    return 0;
}

/* ================================================================
 * 查看归档内容 (list / l)
 * ================================================================ */

static const char *format_size_str(uint64_t bytes, char *buf, size_t bufsz) {
    if (bytes >= 1024ULL * 1024 * 1024)
        snprintf(buf, bufsz, "%.2f GB", bytes / (1024.0 * 1024 * 1024));
    else if (bytes >= 1024 * 1024)
        snprintf(buf, bufsz, "%.2f MB", bytes / (1024.0 * 1024));
    else if (bytes >= 1024)
        snprintf(buf, bufsz, "%.2f KB", bytes / 1024.0);
    else
        snprintf(buf, bufsz, "%" FMT_U64 " B ", bytes);
    return buf;
}

int list_archive(const char *archive_path) {
    FILE *in = fopen(archive_path, "rb");
    if (!in) {
        fprintf(stderr, "错误: 无法打开归档 '%s'\n", archive_path);
        return -1;
    }

    /* 读魔数 */
    char magic[4];
    if (fread(magic, 1, 4, in) != 4) {
        fprintf(stderr, "错误: 无效的归档文件\n");
        fclose(in); return -1;
    }

    const char *fmt;
    if (memcmp(magic, "HUFC", 4) == 0)
        fmt = "Canonical";
    else if (memcmp(magic, "HUFF", 4) == 0)
        fmt = "Traditional";
    else {
        fprintf(stderr, "错误: 魔数不匹配 (%.4s)\n", magic);
        fclose(in); return -1;
    }

    /* 读文件数 */
    uint16_t file_count;
    fread(&file_count, sizeof(uint16_t), 1, in);

    printf("\n");
    printf("归档: %s\n", archive_path);
    printf("格式: %s\n", fmt);
    printf("文件数: %u\n", file_count);
    printf("──────────────────────────────────────────────────────────────\n");
    printf("  %-6s %-10s %-10s %-7s  %s\n",
           "压缩率", "原始大小", "压缩大小", "校验", "文件名");
    printf("──────────────────────────────────────────────────────────────\n");

    uint64_t total_orig = 0, total_comp = 0;

    for (uint16_t i = 0; i < file_count; i++) {
        /* 文件名 */
        uint16_t fname_len;
        fread(&fname_len, sizeof(uint16_t), 1, in);
        char fname[1024];
        fread(fname, 1, fname_len, in);
        fname[fname_len] = '\0';

        /* 原始大小 */
        uint64_t original_size;
        fread(&original_size, sizeof(uint64_t), 1, in);

        /* CRC32 (Canonical 才有) */
        uint32_t crc = 0;
        int has_crc = 0;
        if (memcmp(magic, "HUFC", 4) == 0) {
            fread(&crc, sizeof(uint32_t), 1, in);
            has_crc = 1;
        }

        /* 码长表 / 频率表 */
        uint64_t compressed_size;
        if (memcmp(magic, "HUFC", 4) == 0) {
            /* Canonical: 码长表 256B */
            fseek(in, 256, SEEK_CUR);
        } else {
            /* 传统: 频率表 2048B */
            fseek(in, 2048, SEEK_CUR);
        }

        /* 压缩大小 */
        fread(&compressed_size, sizeof(uint64_t), 1, in);

        total_orig += original_size;
        total_comp += compressed_size;

        /* 格式化 */
        char orig_s[16], comp_s[16];
        format_size_str(original_size, orig_s, sizeof(orig_s));
        format_size_str(compressed_size, comp_s, sizeof(comp_s));

        char ratio_s[8];
        if (original_size > 0)
            snprintf(ratio_s, sizeof(ratio_s), "%.1f%%",
                     100.0 * compressed_size / original_size);
        else
            strcpy(ratio_s, "N/A");

        /* CRC32 显示 */
        char crc_s[12];
        if (has_crc && original_size > 0)
            snprintf(crc_s, sizeof(crc_s), "0x%08X", crc);
        else
            strcpy(crc_s, "—");

        printf("  %-6s %-10s %-10s %-7s  %s\n",
               ratio_s, orig_s, comp_s, crc_s, fname);

        /* 跳过压缩数据 */
        fseek(in, compressed_size, SEEK_CUR);
    }

    /* 汇总 */
    char tot_orig_s[16], tot_comp_s[16];
    format_size_str(total_orig, tot_orig_s, sizeof(tot_orig_s));
    format_size_str(total_comp, tot_comp_s, sizeof(tot_comp_s));

    printf("──────────────────────────────────────────────────────────────\n");
    printf("  总计: %u 文件, %s → %s",
           file_count, tot_orig_s, tot_comp_s);
    if (total_orig > 0)
        printf(" (%.1f%%)\n", 100.0 * total_comp / total_orig);
    else
        printf("\n");

    fclose(in);
    return 0;
}
