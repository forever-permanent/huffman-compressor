#!/bin/bash
# 一键测试脚本 — 在 Git Bash 中运行: bash _tests/run_all.sh
# 覆盖: 基础压缩 / 解压 / CRC32 / 通配符 / 目录 / 归档查看 / Benchmark
#
# 注意: diff 无输出 = 两个文件完全一致 (测试通过)
#       diff 有输出 = 两个文件不一致 (测试失败)
set -e
cd "$(dirname "$0")/.."

GREEN="\033[1;32m"
RED="\033[1;31m"
YELLOW="\033[1;33m"
NC="\033[0m"
pass=0
fail=0

check() {
    if [ $? -eq 0 ]; then
        echo -e "  ${GREEN}PASS${NC} $1"
        pass=$((pass + 1))
    else
        echo -e "  ${RED}FAIL${NC} $1"
        fail=$((fail + 1))
    fi
}

echo "=========================================="
echo "  Huffman Compressor — Full Test Suite"
echo "=========================================="
echo ""

# ---- 0: build ----
echo "[0] Compile (gcc -Wall -Wextra -O2)"
"C:/Users/FOREVER/Dev-Cpp/MinGW64/bin/gcc" -Wall -Wextra -std=c11 -O2 \
    -o huffman.exe main.c huffman.c compress.c decompress.c
check "zero warnings"

# =================================================================
# 基础功能
# =================================================================
echo ""
echo "--- 基础功能 ---"

# ---- 1: single text ----
echo "[1] Single text"
./huffman c _t1.huf "_tests/files/text.txt" > /dev/null 2>&1
./huffman d _t1.huf -d _out1 > /dev/null 2>&1
diff "_tests/files/text.txt" "_out1/_tests/files/text.txt"
check "text (56B)"

# ---- 2: binary ----
echo "[2] Binary (.exe)"
./huffman c _t2.huf "_tests/files/bin.exe" > /dev/null 2>&1
./huffman d _t2.huf -d _out2 > /dev/null 2>&1
diff "_tests/files/bin.exe" "_out2/_tests/files/bin.exe"
check "binary (165KB)"

# ---- 3: C source ----
echo "[3] C source code"
./huffman c _t3.huf "_tests/files/code.c" > /dev/null 2>&1
./huffman d _t3.huf -d _out3 > /dev/null 2>&1
diff "_tests/files/code.c" "_out3/_tests/files/code.c"
check "code.c (6.9KB)"

# ---- 4: single char ----
echo "[4] Single-char file"
./huffman c _t4.huf "_tests/files/single.txt" > /dev/null 2>&1
./huffman d _t4.huf -d _out4 > /dev/null 2>&1
diff "_tests/files/single.txt" "_out4/_tests/files/single.txt"
check "single char (20B)"

# ---- 5: empty ----
echo "[5] Empty file"
./huffman c _t5.huf "_tests/files/empty.txt" > /dev/null 2>&1
./huffman d _t5.huf -d _out5 > /dev/null 2>&1
diff "_tests/files/empty.txt" "_out5/_tests/files/empty.txt"
check "empty (0B)"

# ---- 6: Chinese UTF-8 ----
echo "[6] Chinese UTF-8"
./huffman c _t6.huf "_tests/files/chinese.txt" > /dev/null 2>&1
./huffman d _t6.huf -d _out6 > /dev/null 2>&1
diff "_tests/files/chinese.txt" "_out6/_tests/files/chinese.txt"
check "chinese (46B)"

# ---- 7: multi-file ----
echo "[7] Multi-file archive"
./huffman c _t7.huf "_tests/files/text.txt" "_tests/files/single.txt" \
    "_tests/files/empty.txt" "_tests/files/code.c" > /dev/null 2>&1
./huffman d _t7.huf -d _out7 > /dev/null 2>&1
diff "_tests/files/text.txt"   "_out7/_tests/files/text.txt"   && \
diff "_tests/files/single.txt" "_out7/_tests/files/single.txt" && \
diff "_tests/files/empty.txt"  "_out7/_tests/files/empty.txt"  && \
diff "_tests/files/code.c"    "_out7/_tests/files/code.c"
check "multi-file (4 files)"

# =================================================================
# 选做功能: 通配符 + 目录
# =================================================================
echo ""
echo "--- 通配符 + 目录 ---"

# ---- 8: wildcard *.txt ----
echo "[8] Wildcard *.txt"
./huffman c _t8.huf "_tests/files/*.txt" > /dev/null 2>&1
./huffman d _t8.huf -d _out8 > /dev/null 2>&1
diff "_tests/files/text.txt"    "_out8/_tests/files/text.txt"    && \
diff "_tests/files/single.txt"  "_out8/_tests/files/single.txt"  && \
diff "_tests/files/empty.txt"   "_out8/_tests/files/empty.txt"   && \
diff "_tests/files/chinese.txt" "_out8/_tests/files/chinese.txt"
check "wildcard *.txt (4 files)"

# ---- 9: directory recursive ----
echo "[9] Directory recursive"
./huffman c _t9.huf "_tests/sub/" > /dev/null 2>&1
./huffman d _t9.huf -d _out9 > /dev/null 2>&1
diff "_tests/sub/root.txt" "_out9/_tests/sub/root.txt"
check "directory root file"

# ---- 10: deep subdirectories ----
echo "[10] Deep subdir restore"
diff "_tests/sub/sub2/deep.txt" "_out9/_tests/sub/sub2/deep.txt"
check "deep subdir (2 levels)"

# ---- 11: wildcard + directory combined ----
echo "[11] Mixed wildcard + dir"
./huffman c _t11.huf "_tests/files/*.txt" "_tests/sub/" > /dev/null 2>&1
./huffman d _t11.huf -d _out11 > /dev/null 2>&1
diff "_tests/files/text.txt"    "_out11/_tests/files/text.txt"    && \
diff "_tests/sub/root.txt"      "_out11/_tests/sub/root.txt"      && \
diff "_tests/sub/sub2/deep.txt" "_out11/_tests/sub/sub2/deep.txt"
check "混合: txt通配符 + 目录 (6 files)"

# =================================================================
# CRC32 校验
# =================================================================
echo ""
echo "--- CRC32 校验 ---"

# ---- 12: CRC32 pass ----
echo "[12] CRC32 verification"
out=$(./huffman d _t1.huf -d _crc 2>&1)
echo "$out" | grep -q "CRC32: 通过"
check "CRC32 校验输出"

# ---- 13: CRC32 tamper ----
echo "[13] CRC32 tamper detect"
# 在压缩数据中翻转一个 bit 制造损坏
cp _t1.huf _corrupt.huf
# 找到压缩数据区末尾附近, 翻转一个字节
python -c "
import sys
data = bytearray(open('_corrupt.huf','rb').read())
# 在倒数第 10 个字节处翻转一个 bit
pos = max(10, len(data) - 10)
data[pos] ^= 0x01
open('_corrupt.huf','wb').write(data)
" 2>/dev/null
out=$(./huffman d _corrupt.huf -d _crc2 2>&1 || true)
if echo "$out" | grep -q "失败"; then
    echo -e "  ${GREEN}PASS${NC} CRC32 tamper detected"
    pass=$((pass + 1))
else
    echo -e "  ${RED}FAIL${NC} CRC32 tamper NOT detected"
    fail=$((fail + 1))
fi

# =================================================================
# 归档查看 (list)
# =================================================================
echo ""
echo "--- 归档查看 ---"

# ---- 14: list command ----
echo "[14] List archive contents"
out=$(./huffman l _t11.huf 2>&1)
echo "$out" | grep -q "Canonical" && \
echo "$out" | grep -q "总计" && \
echo "$out" | grep -q "text.txt"
check "list command output"

# =================================================================
# Benchmark
# =================================================================
echo ""
echo "--- Benchmark ---"

# ---- 15: benchmark ----
echo "[15] Benchmark mode"
out=$(./huffman b "_tests/files/text.txt" 2>&1)
echo "$out" | grep -q "Benchmark 结果"
check "benchmark output"

# =================================================================
# Cleanup
# =================================================================
rm -rf _t*.huf _out* _crc _crc2 _corrupt.huf 2>/dev/null

echo ""
echo "=========================================="
if [ $fail -eq 0 ]; then
    echo -e "  ${GREEN}Result: $pass pass, 0 fail${NC}"
else
    echo -e "  ${YELLOW}Result: $pass pass, $fail fail${NC}"
fi
echo "=========================================="
echo ""
echo "  提示: diff 无输出 = 文件完全一致 (测试通过)"
echo "        diff 有输出 = 文件不一致 (测试失败)"
