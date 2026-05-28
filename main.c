#include "huffman.h"
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif

/*
 * main.c — CLI 入口
 *
 * 命令格式 (参考 zip 风格):
 *   compress: huffman c <输出> <文件1> [文件2 ...]
 *   decompress: huffman d <归档> [-d <目录>]
 *   benchmark: huffman b <文件>
 */

static void usage(const char *prog) {
    printf(
        "╔══════════════════════════════════════════╗\n"
        "║   霍夫曼文件压缩器  (Huffman Compressor)  ║\n"
        "╚══════════════════════════════════════════╝\n"
        "\n"
        "用法:\n"
        "  压缩:  %s c <输出.huf> <文件|目录|通配符> ...\n"
        "  解压:  %s d <归档.huf> [-d <输出目录>]\n"
        "  查看:  %s l <归档.huf>\n"
        "  测试:  %s b <文件>\n"
        "\n"
        "示例:\n"
        "  %s c out.huf a.txt b.txt     压缩 a.txt 和 b.txt\n"
        "  %s c out.huf data/ *.txt      压缩目录 + 通配符\n"
        "  %s d out.huf -d ./extract/   解压到 extract 目录\n"
        "  %s l out.huf                 查看归档内容\n"
        "  %s b enwik8                  测试压缩性能\n",
        prog, prog, prog, prog, prog, prog, prog, prog, prog);
}

/* ====== benchmark 模式 ====== */

/* 将字节数转为人类可读格式 (MB/KB) */
static void format_size(char *buf, size_t bufsz, long long bytes) {
    if (bytes >= 1024 * 1024)
        snprintf(buf, bufsz, "%.2f MB", bytes / (1024.0 * 1024.0));
    else if (bytes >= 1024)
        snprintf(buf, bufsz, "%.2f KB", bytes / 1024.0);
    else
        snprintf(buf, bufsz, "%lld B", bytes);
}

static int benchmark(const char *filepath) {
    /* --- 获取原始大小 --- */
    FILE *in = fopen(filepath, "rb");
    if (!in) {
        fprintf(stderr, "错误: 无法打开文件 '%s'\n", filepath);
        return -1;
    }
    fseek(in, 0, SEEK_END);
#ifdef _WIN32
    long long orig_size = _ftelli64(in);
#else
    long long orig_size = ftello(in);
#endif
    rewind(in);

    char orig_str[32], comp_str[32];
    format_size(orig_str, sizeof(orig_str), orig_size);

    /* --- 压缩 --- */
    printf("===== Benchmark =====\n");
    printf("文件:   %s\n", filepath);
    printf("原始:   %" FMT_D64 " 字节 (%s)\n", (long long)orig_size, orig_str);
    printf("压缩中...\n");

    const char *tmp = "benchmark_temp.huf";
    FILE *out = fopen(tmp, "wb");
    if (!out) { fclose(in); return -1; }

    /* 归档头 */
    const char magic[] = "HUFC";
    uint16_t one = 1;
    fwrite(magic, 1, 4, out);
    fwrite(&one, sizeof(uint16_t), 1, out);

    /* basename: 去掉路径前缀避免解压路径嵌套 */
    const char *basename = strrchr(filepath, '/');
    basename = basename ? basename + 1 : filepath;
    const char *bs = strrchr(basename, '\\');
    basename = bs ? bs + 1 : basename;

    clock_t t0 = clock();
    compress_single(in, basename, out);
    fclose(out);
    fclose(in);
    clock_t t1 = clock();

    /* 压缩后大小 */
    FILE *tmpf = fopen(tmp, "rb");
    fseek(tmpf, 0, SEEK_END);
#ifdef _WIN32
    long long comp_size = _ftelli64(tmpf);
#else
    long long comp_size = ftello(tmpf);
#endif
    fclose(tmpf);
    format_size(comp_str, sizeof(comp_str), comp_size);

    double comp_time = (double)(t1 - t0) / CLOCKS_PER_SEC;

    /* --- 解压 --- */
    printf("解压中...\n");
    clock_t t2 = clock();
    decompress_archive(tmp, "benchmark_extract");
    clock_t t3 = clock();
    double decomp_time = (double)(t3 - t2) / CLOCKS_PER_SEC;

    /* --- 验证解压正确性 --- */
    char verify_path[1024];
    snprintf(verify_path, sizeof(verify_path),
             "benchmark_extract/%s", basename);
    FILE *vf = fopen(verify_path, "rb");
    int verified = 0;
    if (vf) {
        fseek(vf, 0, SEEK_END);
#ifdef _WIN32
        long long vf_size = _ftelli64(vf);
#else
        long long vf_size = ftello(vf);
#endif
        fclose(vf);
        verified = (vf_size == orig_size);
    }

    /* --- 打印结果 --- */
    printf("\n┌──────────────────────────────┐\n");
    printf("│         Benchmark 结果        │\n");
    printf("├──────────────────────────────┤\n");
    printf("│ 原始大小:   %6s  (%" FMT_D64 " B) │\n", orig_str, (long long)orig_size);
    printf("│ 压缩后大小: %6s  (%" FMT_D64 " B) │\n", comp_str, (long long)comp_size);
    printf("│ 压缩率:     %7.2f%%           │\n",
           100.0 * comp_size / orig_size);
    printf("│ 空间节省:   %7.2f%%           │\n",
           100.0 * (1.0 - (double)comp_size / orig_size));
    printf("│ 压缩耗时:   %7.3f 秒          │\n", comp_time);
    printf("│ 解压耗时:   %7.3f 秒          │\n", decomp_time);
    printf("│ 数据完整性: %s               │\n",
           verified ? "通过" : "失败");
    printf("└──────────────────────────────┘\n");

    /* 清理 */
    remove(tmp);
    return 0;
}

/* ====== 主函数 ====== */

int main(int argc, char *argv[]) {
#ifdef _WIN32
    SetConsoleOutputCP(65001);  /* 设置控制台为 UTF-8, 中文不乱码 */
#endif

    if (argc < 2) {
        usage(argv[0]);
        return 1;
    }

    /* ---- compress ---- */
    if (strcmp(argv[1], "c") == 0 || strcmp(argv[1], "compress") == 0) {
        if (argc < 4) {
            fprintf(stderr, "用法: %s c <输出.huf> <文件|目录|通配符> ...\n",
                    argv[0]);
            return 1;
        }

        char *output = argv[2];
        /* 剩余参数可能含通配符/目录, 先展开收集 */
        char *files[4096];
        int file_count = collect_files(argc, argv, 3, files, 4096);

        if (file_count <= 0) {
            fprintf(stderr, "错误: 没有匹配到任何文件\n");
            return 1;
        }

        printf("收集到 %d 个文件:\n", file_count);
        for (int i = 0; i < file_count; i++)
            printf("  %s\n", files[i]);

        int ret = compress_files(files, file_count, output);

        /* 释放 collect_files 分配的内存 */
        for (int i = 0; i < file_count; i++)
            free(files[i]);

        return ret;
    }

    /* ---- list ---- */
    else if (strcmp(argv[1], "l") == 0 || strcmp(argv[1], "list") == 0) {
        if (argc < 3) {
            fprintf(stderr, "用法: %s l <归档.huf>\n", argv[0]);
            return 1;
        }
        return list_archive(argv[2]);
    }

    /* ---- decompress ---- */
    else if (strcmp(argv[1], "d") == 0 ||
             strcmp(argv[1], "decompress") == 0) {
        if (argc < 3) {
            fprintf(stderr, "用法: %s d <归档.huf> [-d <输出目录>]\n",
                    argv[0]);
            return 1;
        }

        char *archive = argv[2];
        char *out_dir = ".";  /* 默认为当前目录 */

        /* 解析可选 -d 参数 */
        for (int i = 3; i < argc; i++) {
            if (strcmp(argv[i], "-d") == 0 && i + 1 < argc) {
                out_dir = argv[++i];
            }
        }

        return decompress_archive(archive, out_dir);
    }

    /* ---- benchmark ---- */
    else if (strcmp(argv[1], "b") == 0 || strcmp(argv[1], "benchmark") == 0) {
        if (argc < 3) {
            fprintf(stderr, "用法: %s b <文件>\n", argv[0]);
            return 1;
        }
        return benchmark(argv[2]);
    }

    /* ---- help ---- */
    else if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
        usage(argv[0]);
        return 0;
    }

    /* ---- unknown ---- */
    else {
        fprintf(stderr, "未知命令: %s\n", argv[1]);
        usage(argv[0]);
        return 1;
    }
}
