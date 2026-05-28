# Huffman Compressor — 新手手把手教程

> 打开 **PowerShell**，跟着每一节敲命令。跑完一遍, 你就完全理解了。

---

## 0. 准备工作

```powershell
cd "C:\Users\FOREVER\Desktop\C_Major Assignment\huffman"

# 编译 (如果 huffman.exe 已存在可跳过)
& "C:\Users\FOREVER\Dev-Cpp\MinGW64\bin\gcc.exe" -Wall -Wextra -std=c11 -O2 -o huffman.exe main.c huffman.c compress.c decompress.c
```

---

## 1. 最基本的压缩 & 解压

```powershell
# 造一个文件
Set-Content hello.txt "hello world this is my first huffman test"

# 压缩
.\huffman.exe c hello.huf hello.txt

# 查看归档
.\huffman.exe l hello.huf

# 解压
.\huffman.exe d hello.huf -d out

# 验证: "FC: 未找到差异" = 完全一致
fc.exe hello.txt out\hello.txt
```

**发生了什么**: `huffman c` 读取 hello.txt → 统计每个字节的频率 → 建霍夫曼树 → 编码 → 写入 hello.huf。`huffman d` 反过来: 读归档 → 解码 → 写出 hello.txt。

---

## 2. 四个命令一览

| 命令 | 全称 | 作用 | 示例 |
|------|------|------|------|
| `c` | compress | 压缩 | `.\huffman.exe c a.huf file.txt` |
| `d` | decompress | 解压 | `.\huffman.exe d a.huf -d out\` |
| `l` | list | 查看归档内容 | `.\huffman.exe l a.huf` |
| `b` | benchmark | 性能测试 | `.\huffman.exe b file.txt` |

---

## 3. 压缩 — 五种输入方式

### 3.1 单个文件

```powershell
.\huffman.exe c out.huf hello.txt
```

### 3.2 多个文件 (一次打包)

```powershell
Set-Content a.txt "aaaa"
Set-Content b.txt "bbbb"
Set-Content c.txt "cccc"
.\huffman.exe c multi.huf a.txt b.txt c.txt
.\huffman.exe l multi.huf
```

**输出**:
```
归档包含 3 个文件 (格式: Canonical)
  压缩率 原始大小 压缩大小 校验   文件名
  ...
  总计: 3 文件, 15 B → 285 B
```

### 3.3 通配符 `*`

```powershell
.\huffman.exe c wild.huf "*.txt"
```

`*.txt` 会匹配当前目录所有 .txt 文件。`?` 匹配单个字符, 如 `test?.txt` 匹配 `test1.txt`、`testA.txt`。

### 3.4 目录 (递归, 包含子目录)

```powershell
.\huffman.exe c dir.huf "_tests\sub\"
.\huffman.exe l dir.huf
```

会递归遍历 `_tests\sub\` 下的所有文件, 包括 `sub2\deep.txt`。压缩时保留目录结构, 解压时自动还原。

### 3.5 混合

```powershell
.\huffman.exe c mix.huf "*.txt" "_tests\sub\" hello.txt
```

通配符、目录、单个文件可以混着写。

---

## 4. 解压

```powershell
# 解压到 out\ 目录
.\huffman.exe d multi.huf -d out\

# -d 不写默认解压到当前目录
.\huffman.exe d multi.huf
```

解压时每一行都会显示 CRC32 校验结果:

```
解压中: hello.txt (11 字节)
  CRC32: 通过 (0xXXXXXXXX)
```

CRC32 是数据完整性校验。如果文件在传输或存储中损坏了, 解压时会报 "CRC32: 失败"。

---

## 5. 查看归档内容 (不实际解压)

```powershell
.\huffman.exe l multi.huf
```

输出:

```
归档: multi.huf
格式: Canonical
文件数: 3
──────────────────────────────────────────────────────────────
  压缩率 原始大小 压缩大小 校验   文件名
──────────────────────────────────────────────────────────────
  63.0%  11 B       7 B        0xXXXXXXXX  a.txt
  63.0%  11 B       7 B        0xXXXXXXXX  b.txt
  63.0%  11 B       7 B        0xXXXXXXXX  c.txt
──────────────────────────────────────────────────────────────
  总计: 3 文件, 33 B → 21 B (63.6%)
```

和 `tar -tvf`、`zip -sf` 功能一样 — 看一眼归档里有啥, 不解压。

---

## 6. Benchmark

```powershell
.\huffman.exe b hello.txt
```

输出:

```
===== Benchmark =====
原始大小:       11 B
压缩后大小:     267 B
压缩率:       2427.27%
压缩耗时:     0.001 秒
解压耗时:     0.001 秒
数据完整性:   通过
```

> 小文件 "压缩率" 超过 100% 是正常的 — 文件头 (280 字节) 比文件内容大。换 enwik8 (100MB) 就能看到 63.86% 的压缩率。

---

## 7. 进度条

大文件 (>64KB) 压缩时自动显示进度条:

```powershell
.\huffman.exe c big.huf "_tests\files\bin.exe"
```

输出:
```
  _tests\files\bin.exe  [####################] 100%
```

小文件不会有进度条 (一闪而过没意义)。

---

## 8. 理解六种测试文件类型的意义

| 文件 | 特点 | 对应的代码路径 |
|------|------|---------------|
| `_tests\files\text.txt` (56B) | 普通文本, 多种字符 | 正常树 + 正常编解码 |
| `_tests\files\single.txt` (20个a) | 全文件只有一种字节 | 树只有一个叶子节点, `depth==0` 特殊分支 |
| `_tests\files\empty.txt` (0B) | 空文件 | 频率全为零, 树为 NULL, 跳过编解码 |
| `_tests\files\chinese.txt` (46B) | 含中文 UTF-8 多字节 | 字节值 > 127, 验证非 ASCII 处理 |
| `_tests\files\code.c` (7.5KB) | C 源码 | 中等大小, 典型文本压缩 |
| `_tests\files\bin.exe` (165KB) | 二进制, 含 0~255 全范围字节 | 验证 `fgetc` 返回值用 `int` 而非 `char`, 区分 0xFF 和 EOF |

---

## 9. 一键跑全部测试

```powershell
powershell -ExecutionPolicy Bypass -File .\_tests\run_all.ps1
```

覆盖 16 个测试项, 最后显示:

```
==========================================
  Result: 16 pass, 0 fail
==========================================

  提示: fc 无差异 = 文件完全一致 (测试通过)
        fc 有差异 = 文件不一致 (测试失败)
```

---

## 10. 常见问题

**Q: 小文件压缩后反而变大了?**
A: 正常。每个文件的文件头固定 280 字节 (元数据 + CRC32 + 码长表)。文件越大, 文件头占比越小, 压缩效果越好。100MB 的 enwik8 能达到 36% 的空间节省。

**Q: 为什么比 zip/gzip 压缩率差?**
A: gzip 用了 LZ77 (找重复模式) + Huffman 两级压缩。我们只用了一级 Huffman。Huffman 只消除统计冗余, LZ77 消除字典冗余。答辩时这就是讨论点。

**Q: 压缩后文件损坏了怎么办?**
A: CRC32 校验会检测到。解压时如果看到 "CRC32: 失败", 说明数据已损坏, 需要重新获取压缩包。

**Q: 能压缩文件夹吗?**
A: 能。`.\huffman.exe c out.huf myfolder\` 会递归遍历所有子文件夹, 保留目录结构。解压时自动还原。
