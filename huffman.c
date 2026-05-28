#include "huffman.h"

/* ================================================================
 * CRC32 校验
 * ================================================================ */

/* CRC32 多项式 0xEDB88320 (与 gzip / zip / PNG 相同) */
static uint32_t crc32_tab[256];
static int crc32_ready = 0;

void crc32_init(void) {
    if (crc32_ready) return;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int j = 0; j < 8; j++)
            c = (c & 1) ? (0xEDB88320 ^ (c >> 1)) : (c >> 1);
        crc32_tab[i] = c;
    }
    crc32_ready = 1;
}

uint32_t crc32_update_byte(uint32_t crc, unsigned char byte) {
    return crc32_tab[(crc ^ byte) & 0xFF] ^ (crc >> 8);
}

uint32_t crc32_finalize(uint32_t crc) {
    return crc ^ 0xFFFFFFFF;
}

/* ================================================================
 * 频率统计 (64KB 缓冲 I/O + 可选 CRC32)
 * ================================================================ */

/*
 * 用 fread 64KB 缓冲块读取文件, 统计 0~255 各字节频率.
 * 同时计算原始数据的 CRC32 (如果 crc32 != NULL).
 * 调用结束后 rewind.
 *
 * 为什么用缓冲 I/O 取代 fgetc?
 *   100MB 文件用 fgetc 要调 ~1 亿次函数; 64KB 缓冲只需 ~1600 次 fread.
 *   I/O 效率提升 ~60,000 倍 (系统调用次数减少).
 */
void build_freq_table(FILE *fp, uint64_t freq[256], uint32_t *crc32) {
    memset(freq, 0, 256 * sizeof(uint64_t));
    crc32_init();

    unsigned char buf[65536];  /* 64KB 缓冲区 */
    uint32_t crc = 0xFFFFFFFF;
    size_t n;

    while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) {
        for (size_t i = 0; i < n; i++) {
            unsigned char b = buf[i];
            freq[b]++;
            if (crc32)
                crc = crc32_tab[(crc ^ b) & 0xFF] ^ (crc >> 8);
        }
    }

    if (crc32)
        *crc32 = crc ^ 0xFFFFFFFF;

    rewind(fp);
}

/* ================================================================
 * 最小堆 (优先队列) — 用于构建霍夫曼树
 * ================================================================ */

typedef struct {
    HNode **arr;
    int size;
    int cap;
} MinHeap;

static MinHeap *heap_create(int cap) {
    MinHeap *h = (MinHeap *)malloc(sizeof(MinHeap));
    h->arr = (HNode **)malloc(cap * sizeof(HNode *));
    h->size = 0;
    h->cap = cap;
    return h;
}

static void heap_free(MinHeap *h) {
    free(h->arr);
    free(h);
}

static void heap_swap(HNode **a, HNode **b) {
    HNode *t = *a;
    *a = *b;
    *b = t;
}

/* 入堆: 末尾插入后向上调整 (sift-up) */
static void heap_push(MinHeap *h, HNode *node) {
    int i = h->size++;
    h->arr[i] = node;

    while (i > 0) {
        int parent = (i - 1) / 2;
        if (h->arr[parent]->freq <= h->arr[i]->freq) break;
        heap_swap(&h->arr[parent], &h->arr[i]);
        i = parent;
    }
}

/* 出堆: 取出堆顶后, 用末尾元素替代, 向下调整 (sift-down) */
static HNode *heap_pop(MinHeap *h) {
    HNode *min = h->arr[0];
    h->arr[0] = h->arr[--h->size];

    int i = 0;
    while (1) {
        int smallest = i;
        int left = 2 * i + 1;
        int right = 2 * i + 2;

        if (left < h->size && h->arr[left]->freq < h->arr[smallest]->freq)
            smallest = left;
        if (right < h->size && h->arr[right]->freq < h->arr[smallest]->freq)
            smallest = right;

        if (smallest == i) break;

        heap_swap(&h->arr[i], &h->arr[smallest]);
        i = smallest;
    }
    return min;
}

/* ================================================================
 * 霍夫曼树构建
 * ================================================================ */

/*
 * 构建霍夫曼树的核心算法:
 *  1. 为每个频率 > 0 的字节创建叶子节点, 全部放入最小堆
 *  2. 每次取出频率最小的两个节点, 合并为一个新节点
 *  3. 新节点的频率 = 两子节点频率之和
 *  4. 重复直到堆中只剩一个节点, 即为根节点
 *
 * 时间复杂度: O(n log n), 其中 n = 不同字节的个数 (最多 256)
 *
 * 特殊情况的处理:
 *  - 空文件 (所有频率为 0): 返回 NULL
 *  - 只有一种字节: 堆中只有一个叶子节点, 直接作为根返回
 *    此时该字节的编码在 generate_codes 中设为 "0" (1 bit)
 */
HNode *build_huffman_tree(uint64_t freq[256]) {
    /* 统计有多少个字节出现过 */
    int unique = 0;
    for (int i = 0; i < 256; i++) {
        if (freq[i] > 0) unique++;
    }

    if (unique == 0) return NULL;  /* 空文件 */

    MinHeap *heap = heap_create(unique);

    /* 创建叶子节点并入堆 */
    for (int i = 0; i < 256; i++) {
        if (freq[i] > 0) {
            HNode *node = (HNode *)malloc(sizeof(HNode));
            node->ch = (unsigned char)i;
            node->freq = freq[i];
            node->left = NULL;
            node->right = NULL;
            heap_push(heap, node);
        }
    }

    /* 合并节点直到只剩一个 */
    while (heap->size > 1) {
        HNode *left = heap_pop(heap);
        HNode *right = heap_pop(heap);

        HNode *parent = (HNode *)malloc(sizeof(HNode));
        parent->ch = 0;                     /* 内部节点字符无意义 */
        parent->freq = left->freq + right->freq;
        parent->left = left;
        parent->right = right;

        heap_push(heap, parent);
    }

    HNode *root = heap_pop(heap);
    heap_free(heap);
    return root;
}

/* ================================================================
 * 编码表生成
 * ================================================================ */

/*
 * 从根节点 DFS 遍历霍夫曼树, 生成每个叶子 (字节) 的编码.
 * 左分支 = bit 0, 右分支 = bit 1.
 *
 * path[] 记录当前路径上的 bit 序列.
 * depth 表示当前深度 (也是 path 的有效长度).
 *
 * 关于 bit 在 bytes 中的存储:
 *   使用 MSB (Most Significant Bit) 优先的顺序.
 *   即 bits[0] 的 bit7 是第 0 个 bit, bit6 是第 1 个 bit...
 *   这和 bit writer 的写出顺序一致.
 *
 * 实现: 包装 generate_codes_dfs, 外部只需传入 root 和 codes 数组.
 */

/*
 * 递归生成编码 (内部函数, 不对外暴露).
 * path: 从根到当前节点的 bit 序列 (0 = 左, 1 = 右)
 */
static void generate_codes_dfs(HNode *node, char path[], int depth,
                               HuffmanCode codes[256]) {
    /* 叶子节点 */
    if (node->left == NULL && node->right == NULL) {
        HuffmanCode *code = &codes[node->ch];

        if (depth == 0) {
            /* 特殊: 整个文件只有一种字节, 分配 1-bit 编码 0 */
            code->bits[0] = 0x00;  /* MSB 是 0 */
            code->len = 1;
        } else {
            code->len = depth;
            memset(code->bits, 0, sizeof(code->bits));
            /* 把 path[0..depth-1] 逐 bit 存入 bits[] */
            for (int i = 0; i < depth; i++) {
                if (path[i]) {
                    int byte_idx = i / 8;
                    int bit_idx = i % 8;
                    code->bits[byte_idx] |= (unsigned char)(1 << (7 - bit_idx));
                }
            }
        }
        return;
    }

    /* 左子树 (bit 0) */
    if (node->left) {
        path[depth] = 0;
        generate_codes_dfs(node->left, path, depth + 1, codes);
    }

    /* 右子树 (bit 1) */
    if (node->right) {
        path[depth] = 1;
        generate_codes_dfs(node->right, path, depth + 1, codes);
    }
}

/* 对外接口 */
void generate_codes(HNode *root, HuffmanCode codes[256]) {
    memset(codes, 0, 256 * sizeof(HuffmanCode));

    if (root == NULL) return;

    char path[256];
    generate_codes_dfs(root, path, 0, codes);
}

/* ================================================================
 * 树释放 (递归后序遍历)
 * ================================================================ */

void free_tree(HNode *root) {
    if (root == NULL) return;
    free_tree(root->left);
    free_tree(root->right);
    free(root);
}

/* ================================================================
 * Bit 写入器 — 按 bit 级别写入文件
 * ================================================================ */

/*
 * 为什么需要 bit 写入器?
 *   霍夫曼编码是变长的 (例如 A=101, B=01), 长度不一定是 8 的倍数.
 *   我们需要逐 bit 写入, 攒满 8 个 bit 后一次写入一个字节.
 *
 * 写入顺序: MSB first (高位先写).
 *   例如 code.bits[0] 的 bit7 最先写, bit0 最后写.
 *   然后 bits[1] 的 bit7, ...
 */
void bw_init(BitWriter *bw, FILE *fp) {
    bw->buf = 0;
    bw->count = 0;
    bw->fp = fp;
}

void bw_write_bit(BitWriter *bw, int bit) {
    /* 左移腾出新位, 放入 bit */
    bw->buf = (bw->buf << 1) | (bit & 1);
    bw->count++;

    if (bw->count == 8) {
        fwrite(&bw->buf, 1, 1, bw->fp);
        bw->buf = 0;
        bw->count = 0;
    }
}

/*
 * 写入一个完整的霍夫曼编码 (连写 len 个 bit)
 */
void bw_write_code(BitWriter *bw, const HuffmanCode *code) {
    for (int i = 0; i < code->len; i++) {
        int byte_idx = i / 8;
        int bit_idx = i % 8;
        int bit = (code->bits[byte_idx] >> (7 - bit_idx)) & 1;
        bw_write_bit(bw, bit);
    }
}

/*
 * 刷新 bit 缓冲: 将剩余不足 8 个 bit 左对齐后写入.
 * 解压时, 文件末尾多余的 0 bit 会被忽略 (因为解压器
 * 按 original_size 的字节数停止, 而不是按 bit 数).
 */
void bw_flush(BitWriter *bw) {
    if (bw->count > 0) {
        bw->buf <<= (8 - bw->count);
        fwrite(&bw->buf, 1, 1, bw->fp);
        bw->buf = 0;
        bw->count = 0;
    }
}

/* ================================================================
 * Bit 读取器 — 按 bit 级别从文件读取
 * ================================================================ */

/*
 * 读取顺序与写入顺序一致: MSB first.
 * 每次 fread 读入 1 个字节到 buf, 然后从高位到低位逐 bit 返回.
 *
 * 返回 -1 表示文件意外结束 (数据损坏或格式错误).
 */
void br_init(BitReader *br, FILE *fp) {
    br->buf = 0;
    br->count = 0;  /* 初始为 0, 触发第一次 fread */
    br->fp = fp;
}

int br_read_bit(BitReader *br) {
    if (br->count == 0) {
        if (fread(&br->buf, 1, 1, br->fp) != 1)
            return -1;  /* EOF 或读取错误 */
        br->count = 8;
    }
    br->count--;
    return (br->buf >> br->count) & 1;
}

/* ================================================================
 * Canonical Huffman — 码长提取 / 编码生成 / 树重建
 * ================================================================ */

/* DFS 辅助: 遍历树, 到叶子时记录深度 (即码长) */
static void get_lengths_dfs(HNode *node, int depth, uint8_t lengths[256]) {
    if (node->left == NULL && node->right == NULL) {
        lengths[node->ch] = (depth == 0) ? 1 : (uint8_t)depth;
        return;
    }
    if (node->left)  get_lengths_dfs(node->left,  depth + 1, lengths);
    if (node->right) get_lengths_dfs(node->right, depth + 1, lengths);
}

/*
 * 从霍夫曼树提取每个字节的码长.
 * 结果: lengths[byte] = 码长 (0 表示该字节在文件中未出现).
 */
void get_code_lengths(HNode *root, uint8_t lengths[256]) {
    memset(lengths, 0, 256);
    if (root == NULL) return;
    get_lengths_dfs(root, 0, lengths);
}

/*
 * 从码长表按 Canonical Huffman 规则生成编码.
 *
 * 规则:
 *  1. 统计每种码长的符号数量
 *  2. 计算每种码长的起始 code 值:
 *     next_code[len] = (next_code[len-1] + count[len-1]) << 1
 *  3. 按符号顺序 (0~255) 依次分配 code, 等长码连续递增
 *
 * 这样保证: 给定同一份码长表, 任何实现都能生成完全相同的码表.
 * 这就是 "Canonical" (规范化) 的含义.
 */
void build_canonical_codes(const uint8_t lengths[256], CanonCode codes[256]) {
    memset(codes, 0, 256 * sizeof(CanonCode));

    /* 统计每种码长的符号数, 并记录最大码长 */
    int bl_count[256] = {0};
    int max_len = 0;
    for (int i = 0; i < 256; i++) {
        int len = lengths[i];
        if (len > 0) {
            bl_count[len]++;
            if (len > max_len) max_len = len;
            codes[i].len = len;
        }
    }

    if (max_len == 0) return;  /* 空文件 */

    /*
     * 计算每种码长的起始 code.
     * next_code[len] 是长度为 len 的第一个 code 值.
     *
     * 递推关系:
     *   code[len] = (code[len-1] + count[len-1]) << 1
     *
     * 解释: 把前一级的所有码向后挪一位 (左移), 最低位补 0.
     * 这保证了短码是长码的前缀.
     */
    uint32_t code = 0;
    uint32_t next_code[256];
    bl_count[0] = 0;
    for (int bits = 1; bits <= max_len; bits++) {
        code = (code + bl_count[bits - 1]) << 1;
        next_code[bits] = code;
    }

    /* 按符号顺序分配 code */
    for (int i = 0; i < 256; i++) {
        int len = lengths[i];
        if (len > 0) {
            codes[i].code = next_code[len]++;
        }
    }
}

/*
 * 从 Canonical 编码表重建霍夫曼树 (供解压端使用).
 *
 * 对每个有编码的符号, 逐 bit (MSB 优先) 在树中创建路径,
 * 到达最终位置时设置叶子节点的 ch 值.
 *
 * 注意: Canonical code 的 MSB 是 bit (len-1), LSB 是 bit 0.
 * 解码时 br_read_bit 按 MSB 优先顺序读取, 所以建树时也要
 * 从 MSB 到 LSB 逐 bit 构建路径.
 */
HNode *build_tree_from_codes(const CanonCode codes[256]) {
    HNode *root = (HNode *)calloc(1, sizeof(HNode));
    if (!root) return NULL;

    for (int i = 0; i < 256; i++) {
        int len = codes[i].len;
        if (len == 0) continue;

        uint32_t code = codes[i].code;
        HNode *cur = root;

        /* MSB → LSB 逐 bit 建路径 */
        for (int b = len - 1; b >= 0; b--) {
            int bit = (code >> b) & 1;
            if (bit == 0) {
                if (!cur->left)
                    cur->left = (HNode *)calloc(1, sizeof(HNode));
                cur = cur->left;
            } else {
                if (!cur->right)
                    cur->right = (HNode *)calloc(1, sizeof(HNode));
                cur = cur->right;
            }
        }
        cur->ch = (unsigned char)i;
    }

    return root;
}

/* ================================================================
 * Canonical 编码写入
 * ================================================================ */

/*
 * 写入一个 Canonical 编码 (逐 bit, MSB 优先).
 * 和 bw_write_code 功能相同, 但参数是 uint32_t + len 而非 HuffmanCode.
 */
void bw_write_canonical(BitWriter *bw, uint32_t code, int len) {
    for (int i = len - 1; i >= 0; i--) {
        bw_write_bit(bw, (code >> i) & 1);
    }
}

/* ================================================================
 * 通配符匹配
 * ================================================================ */

/*
 * 支持 * (匹配任意字符序列) 和 ? (匹配单个字符).
 * 递归实现: 遇到 * 时尝试匹配 0 个或 1 个字符.
 *
 * 例如:
 *   wildcard_match("*.txt", "hello.txt") → 1
 *   wildcard_match("test?.c",  "test1.c") → 1
 *   wildcard_match("test?.c",  "test12.c") → 0
 */
int wildcard_match(const char *pattern, const char *str) {
    /* 模式结束 → 字符串也必须结束才算匹配 */
    if (*pattern == '\0') return *str == '\0';

    if (*pattern == '*') {
        /* 匹配 0 个字符 或 匹配 1 个字符后继续 */
        if (wildcard_match(pattern + 1, str)) return 1;
        if (*str && wildcard_match(pattern, str + 1)) return 1;
        return 0;
    }

    if (*pattern == '?' || *pattern == *str) {
        if (*str == '\0') return 0;
        return wildcard_match(pattern + 1, str + 1);
    }

    return 0;
}

/* ================================================================
 * 目录判断 / 文件收集
 * ================================================================ */

#ifdef _WIN32
#include <io.h>
#include <windows.h>

/*
 * Windows: 用 GetFileAttributes 判断目录.
 * 返回值: 1=目录, 0=文件, -1=不存在
 */
int is_directory(const char *path) {
    DWORD attr = GetFileAttributesA(path);
    if (attr == INVALID_FILE_ATTRIBUTES) return -1;
    return (attr & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0;
}

/* Windows 通配符展开: 用 _findfirst/_findnext */
static int expand_one(const char *pattern, char *files[], int max, int count) {
    struct _finddata_t fd;
    intptr_t handle = _findfirst(pattern, &fd);
    if (handle == -1) return count;

    do {
        if (strcmp(fd.name, ".") == 0 || strcmp(fd.name, "..") == 0)
            continue;
        if (count >= max) break;

        /* 拼接路径前缀 */
        /* 找出 pattern 中最后一个 / 或 \ */
        char dir[1024] = "";
        const char *slash = strrchr(pattern, '/');
        const char *bslash = strrchr(pattern, '\\');
        const char *sep = (slash > bslash) ? slash : bslash;
        if (sep) {
            size_t dirlen = (size_t)(sep - pattern + 1);
            memcpy(dir, pattern, dirlen);
            dir[dirlen] = '\0';
        }

        char fullpath[1024];
        snprintf(fullpath, sizeof(fullpath), "%s%s", dir, fd.name);
        files[count] = strdup(fullpath);
        if (files[count]) count++;
    } while (_findnext(handle, &fd) == 0);

    _findclose(handle);
    return count;
}

/* Windows 递归目录遍历 */
static int walk_dir(const char *path, char *files[], int max, int count) {
    /* 去掉尾部多余的 / */
    char clean_path[1024];
    strncpy(clean_path, path, sizeof(clean_path) - 1);
    clean_path[sizeof(clean_path) - 1] = '\0';
    size_t len = strlen(clean_path);
    while (len > 0 && (clean_path[len - 1] == '/' || clean_path[len - 1] == '\\'))
        clean_path[--len] = '\0';

    char search[1024];
    snprintf(search, sizeof(search), "%s/*", clean_path);

    struct _finddata_t fd;
    intptr_t handle = _findfirst(search, &fd);
    if (handle == -1) return count;

    do {
        if (strcmp(fd.name, ".") == 0 || strcmp(fd.name, "..") == 0)
            continue;
        if (count >= max) break;

        char fullpath[1024];
        snprintf(fullpath, sizeof(fullpath), "%s/%s", clean_path, fd.name);

        if (fd.attrib & _A_SUBDIR) {
            /* 递归进入子目录 */
            count = walk_dir(fullpath, files, max, count);
        } else {
            files[count] = strdup(fullpath);
            if (files[count]) count++;
        }
    } while (_findnext(handle, &fd) == 0);

    _findclose(handle);
    return count;
}

#else
/* POSIX 实现 */
#include <dirent.h>
#include <sys/stat.h>

int is_directory(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0) return -1;
    return S_ISDIR(st.st_mode) ? 1 : 0;
}

static int expand_one(const char *pattern, char *files[], int max, int count) {
    /* POSIX: 用 glob 或手动解析目录 + 匹配 */
    /* 简化实现: 提取目录部分, readdir + wildcard_match */
    char dir[1024] = ".";
    char pat[1024];
    const char *slash = strrchr(pattern, '/');
    if (slash) {
        size_t len = (size_t)(slash - pattern);
        memcpy(dir, pattern, len);
        dir[len] = '\0';
        strcpy(pat, slash + 1);
    } else {
        /* 检查是否有 \\ */
        const char *bslash = strrchr(pattern, '\\');
        if (bslash) {
            size_t len = (size_t)(bslash - pattern);
            memcpy(dir, pattern, len);
            dir[len] = '\0';
            strcpy(pat, bslash + 1);
        } else {
            strcpy(pat, pattern);
        }
    }

    DIR *dp = opendir(dir);
    if (!dp) return count;

    struct dirent *entry;
    while ((entry = readdir(dp)) != NULL && count < max) {
        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0)
            continue;
        if (wildcard_match(pat, entry->d_name)) {
            char full[1024];
            snprintf(full, sizeof(full), "%s/%s", dir, entry->d_name);
            files[count] = strdup(full);
            if (files[count]) count++;
        }
    }
    closedir(dp);
    return count;
}

static int walk_dir(const char *path, char *files[], int max, int count) {
    DIR *dp = opendir(path);
    if (!dp) return count;

    struct dirent *entry;
    while ((entry = readdir(dp)) != NULL && count < max) {
        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0)
            continue;

        char full[1024];
        snprintf(full, sizeof(full), "%s/%s", path, entry->d_name);

        struct stat st;
        if (stat(full, &st) != 0) continue;

        if (S_ISDIR(st.st_mode)) {
            count = walk_dir(full, files, max, count);
        } else {
            files[count] = strdup(full);
            if (files[count]) count++;
        }
    }
    closedir(dp);
    return count;
}
#endif /* _WIN32 / POSIX */

/*
 * 检查字符串是否包含通配符 * 或 ?
 */
static int has_wildcard(const char *s) {
    return strchr(s, '*') != NULL || strchr(s, '?') != NULL;
}

/*
 * 收集命令行参数中的所有文件.
 * 对每个 arg:
 *   - 含通配符 → 展开匹配
 *   - 是目录   → 递归遍历
 *   - 普通文件 → 直接加入
 */
int collect_files(int argc, char *argv[], int start,
                  char *files[], int max) {
    int count = 0;

    for (int i = start; i < argc && count < max; i++) {
        const char *arg = argv[i];

        if (has_wildcard(arg)) {
            /* 通配符展开 */
            count = expand_one(arg, files, max, count);
        } else {
            int dir_type = is_directory(arg);
            if (dir_type == 1) {
                /* 目录 → 递归遍历 */
                count = walk_dir(arg, files, max, count);
            } else if (dir_type == 0) {
                /* 普通文件 */
                files[count] = strdup(arg);
                if (files[count]) count++;
            } else {
                fprintf(stderr, "警告: '%s' 不存在, 跳过\n", arg);
            }
        }
    }

    return count;
}
