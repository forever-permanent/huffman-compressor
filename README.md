# Huffman Compressor — 使用说明书

## 项目简介

基于 **Canonical Huffman 编码**的命令行文件压缩工具，使用 C 语言编写。支持通配符、目录递归、CRC32 校验、进度条。

---

## 编译

```bash
# Git Bash / Linux
gcc -Wall -Wextra -std=c11 -O2 -o huffman.exe main.c huffman.c compress.c decompress.c
```

```powershell
# PowerShell
& "C:\Users\FOREVER\Dev-Cpp\MinGW64\bin\gcc.exe" -Wall -Wextra -std=c11 -O2 -o huffman.exe main.c huffman.c compress.c decompress.c
```

或使用 Makefile：

```bash
make
```

---

## 命令速查

> Git Bash 用 `./huffman`，PowerShell 用 `.\huffman.exe`，下文以 Git Bash 为例。

| 命令 | 简写 | 作用 |
|------|------|------|
| `compress` | `c` | 压缩文件 |
| `decompress` | `d` | 解压文件 |
| `list` | `l` | 查看归档内容 |
| `benchmark` | `b` | 性能测试 |

---

## 1. 压缩

```bash
# 单文件
./huffman c output.huf file.txt

# 多文件
./huffman c output.huf a.txt b.txt c.txt

# 通配符
./huffman c output.huf "*.txt"
./huffman c output.huf "src/*.c"

# 目录（递归）
./huffman c output.huf myfolder/

# 混合使用
./huffman c output.huf "*.txt" data/ bin.exe
```

大文件 (>64KB) 自动显示进度条：

```
  bigfile.bin  [########            ]  40%
```

---

## 2. 解压

```bash
# 解压到当前目录
./huffman d output.huf

# 解压到指定目录
./huffman d output.huf -d extract/

# 解压自动创建嵌套目录
```

解压时自动 CRC32 校验：

```
解压中: text.txt (56 字节)
  CRC32: 通过 (0xD3EC9C24)
```

---

## 3. 查看归档内容

```bash
./huffman l output.huf
```

输出：

```
归档: output.huf
格式: Canonical
文件数: 6
──────────────────────────────────────────────────────────────
  压缩率 原始大小 压缩大小 校验   文件名
──────────────────────────────────────────────────────────────
  63.0%  46 B       29 B       0x2EFBE056  chinese.txt
  15.0%  20 B       3 B        0x266F8BCE  single.txt
  50.0%  56 B       28 B       0xD3EC9C24  text.txt
──────────────────────────────────────────────────────────────
  总计: 6 文件, 193 B → 94 B (48.7%)
```

---

## 4. Benchmark

```bash
./huffman b enwik8
```

输出压缩率、压缩/解压时间、空间节省等指标。

---

## 环境要求

| 项目 | 说明 |
|------|------|
| 操作系统 | Windows / Linux |
| 编译器 | GCC ≥ 4.9 (MinGW / MSYS2 / Linux GCC) |
| 标准 | C11 |
| 依赖 | 无第三方库（纯 C 标准库 + Windows API） |

---

## 程序结构

```
huffman/
├── huffman.h        # 头文件：数据结构 + 函数声明
├── huffman.c        # 核心算法：建树、编码、CRC32、bit I/O
├── compress.c       # 压缩模块：归档写入、进度条
├── decompress.c     # 解压模块：归档读取、CRC32 校验
├── main.c           # CLI 入口：命令解析
├── Makefile         # 编译脚本
├── _tests/          # 测试套件
│   ├── files/       #   测试文件 (6 个)
│   ├── sub/         #   目录结构测试
│   ├── run_all.sh   #   一键测试 Bash 版 (16 项)
│   ├── run_all.ps1  #   一键测试 PowerShell 版 (16 项)
│   ├── dev_process.md  #   开发流程文档
│   └── TUTORIAL.md  #   新手手把手教程
└── benchmark_data/  # Benchmark 数据集 (enwik8 100MB)
```

---

## 一键测试

```bash
# Git Bash
bash _tests/run_all.sh

# PowerShell
powershell -ExecutionPolicy Bypass -File .\_tests\run_all.ps1
```

覆盖 16 个测试项：6 种文件类型、通配符、目录递归、CRC32 校验、CRC32 篡改检测、归档查看、Benchmark。

```
==========================================
  Result: 16 pass, 0 fail
==========================================
```

---

## 归档格式

```mermaid
flowchart TD
    MAGIC["MAGIC: HUFC (4B)"]
    COUNT["FILE COUNT (2B)"]
    FNAME["FILENAME LEN (2B) + NAME (var)"]
    SIZE["ORIGINAL SIZE (8B)"]
    CRC["CRC32 (4B)"]
    TABLE["CODE LENGTH TABLE (256B)"]
    CSIZE["COMPRESSED SIZE (8B)"]
    DATA["COMPRESSED DATA (var)"]
    MORE["FILE 2, FILE 3 ..."]

    MAGIC --> COUNT
    COUNT --> FNAME
    FNAME --> SIZE
    SIZE --> CRC
    CRC --> TABLE
    TABLE --> CSIZE
    CSIZE --> DATA
    DATA --> MORE
```

> 预览中右键图 → **Save as PNG** 即可导出使用。

---

## 特性一览

| 特性 | 说明 |
|------|------|
| Canonical Huffman | 码长表 256B，比传统频率表 (2048B) 节省 87.5% 文件头 |
| CRC32 校验 | 多项式 0xEDB88320，与 gzip/zip 同一标准 |
| 通配符 `*` `?` | 支持多文件匹配 |
| 目录递归 | 子目录自动遍历，保留目录结构 |
| 64KB 缓冲 I/O | fread 块读取，比 fgetc 快 3x |
| 进度条 | 大文件自动显示 |
| 新旧格式兼容 | 可读取旧版 "HUFF" 格式 |

---

## 答辩要点

1. **算法** — 霍夫曼树构建（最小堆 O(n log n)）→ Canonical 编码生成 → 解压从码长重建树
2. **格式设计** — 自定义二进制归档（魔数 + 元数据 + 变长码表 + 压缩数据）
3. **Canonical 改进** — 码长表替代频率表，文件头减少 87.5%
4. **CRC32** — 工业标准（gzip/zip/PNG），逐字节增量校验
5. **性能** — 64KB 缓冲 I/O 将 100MB 文件压缩时间从 6.5s 降到 2.2s
6. **工程** — 零编译警告、16 项自动化测试、6 种边界情况覆盖
