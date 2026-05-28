# Huffman Compressor — 开发流程

## 总览

```mermaid
flowchart TD
    A[阅读三个文档] --> B[选题: 霍夫曼 vs Codeforces]
    B --> C{霍夫曼更难但答辩更有料}
    C --> D[定下: 霍夫曼编码文件压缩]

    D --> E[搭建开发环境 Dev-C++ MinGW]
    E --> F[设计数据结构 + 文件格式]

    F --> G[v0.1 基础功能]

    subgraph v0.1["v0.1 基础功能 (6 个源文件)"]
        G1[频率统计 + 建树] --> G2[编码表生成]
        G2 --> G3[单文件压缩/解压]
        G3 --> G4[CLI 命令行 c/d/b]
        G4 --> G5[多文件打包归档]
    end

    G --> H[测试 & 修 Bug]

    subgraph bugs["v0.1 修复的问题"]
        H1["编译器找不到"] --> H1f["定位 Dev-C++ MinGW 路径"]
        H2["%llu 格式警告"] --> H2f["改用 %I64u 宏"]
        H3["generate_codes 重复定义"] --> H3f["删除残留代码"]
        H4["mkdir 宏名冲突"] --> H4f["改为普通函数"]
        H5["多文件解压位指针错位"] --> H5f["解码后统一 fseek 跳过"]
        H6["终端中文乱码"] --> H6f["SetConsoleOutputCP(65001)"]
        H7["测试脚本 set -e 截断"] --> H7f["((pass++)) 改 pass=$((pass+1))"]
    end

    H --> I[v1.0 基础完成]

    I --> J[Benchmark + 对比]
    J --> J1["enwik8 100MB: 63.86% 压缩率"]
    J --> J2["与 gzip 对比 (36.52%)"]
    J --> J3["6 类测试文件: 全部 diff 通过"]

    J --> K[v2.0 Canonical Huffman]

    subgraph v2.0["v2.0 Canonical 优化"]
        K1["码长表 (256B) 替代频率表 (2048B)"]
        K2["Canonical 编码生成算法"]
        K3["解压端从码长重建树"]
        K4["魔数 HUFC 标记新格式"]
        K5["向后兼容读取旧 HUFF 格式"]
    end

    K --> L[v3.0 通配符 + 目录]

    subgraph v3.0["v3.0 选做功能"]
        L1["通配符 * 和 ? 匹配"]
        L2["Windows _findfirst 展开"]
        L3["递归目录遍历"]
        L4["解压自动创建嵌套目录"]
        L5["路径尾部斜杠清洗"]
    end

    L --> M[v4.0 CRC32 + 缓冲 I/O]

    subgraph v4.0["v4.0 数据完整性 + 性能"]
        M1["CRC32 校验 (多项式 0xEDB88320)"]
        M2["文件头存 4 字节 CRC32"]
        M3["解压逐字节增量计算比对"]
        M4["64KB fread 缓冲替代 fgetc"]
        M5["100MB 压缩从 6.5s 降到 2.2s"]
    end

    M --> N[v5.0 归档查看 + 进度条]

    subgraph v5.0["v5.0 用户体验"]
        N1["l/list 命令: 归档内容列表"]
        N2["文件名 CRC32 压缩率 一览表"]
        N3[">64KB 大文件自动进度条"]
        N4["[####      ] 40% 实时刷新"]
    end

    N --> O[功能完成]
    O --> P[待做: 设计文档 + 答辩 PPT]
```

---



## 文件格式演进

```mermaid
flowchart LR
    subgraph v1["v1.0: 频率表格式"]
        direction TB
        A1["Magic: HUFF"] --> A2["文件数"]
        A2 --> A3["文件名 (变长)"]
        A3 --> A4["原始大小 (8B)"]
        A4 --> A5["频率表 (256×8 = 2048B)"]
        A5 --> A6["压缩大小 (8B)"]
        A6 --> A7["压缩数据 (变长)"]
    end

    subgraph v2["v4.0: Canonical + CRC32 (当前)"]
        direction TB
        B1["Magic: HUFC"] --> B2["文件数"]
        B2 --> B3["文件名 (变长)"]
        B3 --> B4["原始大小 (8B)"]
        B4 --> B5["CRC32 (4B) ✨"]
        B5 --> B6["码长表 (256B) ✨"]
        B6 --> B7["压缩大小 (8B)"]
        B7 --> B8["压缩数据 (变长)"]
    end

    v1 -.-> |"文件头 2064B → 280B (-86%)"| v2
```

---

## 性能对比 (enwik8 100MB)

```mermaid
flowchart LR
    subgraph before["旧版 (fgetc)"]
        B1["压缩: 6.47 秒"]
        B2["解压: 5.01 秒"]
    end

    subgraph after["新版 (fread 64KB)"]
        A1["压缩: 2.20 秒 (2.94x)"]
        A2["解压: 3.78 秒 (1.33x)"]
    end

    before --> |"64KB 缓冲 I/O"| after
```

---

## 关键 Bug 追踪

```mermaid
flowchart TD
    BUG1["Bug: 单字符文件解码后文件指针错位"]
    BUG1 --> SYM1["症状: 多文件归档中第 3 个文件解压失败 (路径变为 .//)"]
    SYM1 --> ROOT1["根因: 单字符走特殊路径跳过 BitReader, 文件指针不动"]
    ROOT1 --> FIX1["修复: 所有解码路径统一 fseek 跳过 compressed_size 字节"]

    BUG2["Bug: 目录路径双斜杠 //"]
    BUG2 --> SYM2["症状: walk_dir 产生 test_files//bin.exe, fopen 失败"]
    SYM2 --> ROOT2["根因: 用户输入带尾部 /, 拼接后产生 //"]
    ROOT2 --> FIX2["修复: walk_dir 入口处清洗尾部斜杠"]

    BUG3["Bug: 解压嵌套目录不存在"]
    BUG3 --> SYM3["症状: out_dir/a/b/c.txt 中间目录未创建"]
    SYM3 --> ROOT3["根因: make_dir 只创建顶层目录"]
    ROOT3 --> FIX3["修复: 遍历输出路径, 逐层创建所有父目录"]

    BUG4["Bug: 测试脚本被 set -e 截断"]
    BUG4 --> SYM4["症状: 只输出第 0 个测试就终止"]
    SYM4 --> ROOT4["根因: ((pass++)) 在 pass=0 时 ((0))=false, 退出码 1"]
    ROOT4 --> FIX4["修复: 改为 pass=$((pass + 1))"]

    BUG5["Bug: format_size_str MB 除数错误"]
    BUG5 --> SYM5["症状: enwik8 的 95MB 显示为 0.09 MB"]
    SYM5 --> ROOT5["根因: MB 分支用了 GB 的除数 (1024^3)"]
    ROOT5 --> FIX5["修复: 改为 1024*1024"]
```

---

## 当前功能矩阵

```mermaid
flowchart LR
    subgraph cmds["CLI 命令"]
        C1["c / compress<br/>压缩"]
        C2["d / decompress<br/>解压"]
        C3["l / list<br/>查看归档"]
        C4["b / benchmark<br/>性能测试"]
    end

    subgraph features["特性"]
        F1["Canonical Huffman"]
        F2["CRC32 校验"]
        F3["通配符 * ?"]
        F4["目录递归"]
        F5["64KB 缓冲 I/O"]
        F6["压缩进度条"]
        F7["新旧格式兼容"]
        F8["嵌套目录解压"]
    end

    subgraph quality["质量"]
        Q1["16 个自动化测试"]
        Q2["6 类边界覆盖"]
        Q3["零编译警告"]
        Q4["Bash + PowerShell 双终端"]
    end

    C1 & C2 & C3 & C4 --> F1
    F1 --> F2 & F7
    C1 --> F3 & F4 & F5 & F6
    C2 --> F8
    quality --> Q1 & Q2 & Q3 & Q4
```

---

## 命令行速查

```bash
# === Git Bash / Linux ===

# 压缩 (支持通配符 + 目录 + 进度条)
./huffman c out.huf file.txt
./huffman c out.huf *.c data/

# 解压 (自动创建目录 + CRC32 校验)
./huffman d out.huf -d extract/

# 查看归档内容
./huffman l out.huf

# Benchmark
./huffman b enwik8

# 一键测试
bash _tests/run_all.sh
```

```powershell
# === PowerShell ===

# 编译
& "C:\Users\FOREVER\Dev-Cpp\MinGW64\bin\gcc.exe" -Wall -Wextra -std=c11 -O2 -o huffman.exe main.c huffman.c compress.c decompress.c

# 压缩
.\huffman.exe c out.huf file.txt
.\huffman.exe c out.huf "*.txt" data\

# 解压
.\huffman.exe d out.huf -d extract\

# 查看
.\huffman.exe l out.huf

# Benchmark
.\huffman.exe b enwik8

# 验证 (FC: 未找到差异 = 一致)
fc.exe file.txt out\file.txt

# 一键测试
powershell -ExecutionPolicy Bypass -File .\_tests\run_all.ps1
```

---

## 测试覆盖矩阵

```mermaid
flowchart LR
    subgraph inputs["测试输入"]
        T1["纯文本 56B"]
        T2["二进制 165KB"]
        T3["单字符 20B"]
        T4["空文件 0B"]
        T5["中文UTF-8 46B"]
        T6["多文件打包"]
        T7["通配符 *.txt"]
        T8["目录递归"]
        T9["深子目录"]
        T10["enwik8 100MB"]
    end

    subgraph verify["验证手段"]
        V1["diff 对比"]
        V2["CRC32 校验"]
        V3["目录结构还原"]
        V4["进度条显示"]
    end

    T1 & T2 & T3 & T4 & T5 & T6 & T7 & T8 & T9 & T10 --> V1
    T10 --> V4
    T1 & T2 & T3 & T5 & T8 & T9 --> V2
    T8 & T9 --> V3
```
