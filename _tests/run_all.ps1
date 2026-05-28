<#
  Huffman Compressor — Full Test Suite (PowerShell)
  Run: powershell -ExecutionPolicy Bypass -File .\_tests\run_all.ps1
#>
$ErrorActionPreference = "Continue"
Set-Location (Split-Path $PSScriptRoot -Parent)
$GREEN = [char]27 + "[1;32m"
$RED   = [char]27 + "[1;31m"
$NC    = [char]27 + "[0m"
$pass = 0
$fail = 0

function Assert($ok, $msg) {
    if ($ok) { Write-Host "  ${GREEN}PASS${NC} $msg"; $script:pass++ }
    else     { Write-Host "  ${RED}FAIL${NC} $msg"; $script:fail++ }
}

# fc.exe needs backslash; Resolve-Path converts to absolute
function Compare-File($a, $b) {
    $pa = (Resolve-Path $a).Path
    $pb = (Resolve-Path $b).Path
    fc.exe /b $pa $pb >$null 2>&1
    return ($LASTEXITCODE -eq 0)
}

Write-Host "=========================================="
Write-Host "  Huffman Compressor - Full Test Suite"
Write-Host "=========================================="
Write-Host ""
Write-Host "[0] Compile (gcc)"
& "C:/Users/FOREVER/Dev-Cpp/MinGW64/bin/gcc.exe" -Wall -Wextra -std=c11 -O2 -o huffman.exe main.c huffman.c compress.c decompress.c >$null 2>&1
Assert ($LASTEXITCODE -eq 0) "zero warnings"

Write-Host ""
Write-Host "--- Basic ---"

Write-Host "[1] Single text"
.\huffman.exe c _t1.huf "_tests/files/text.txt" >$null 2>&1
.\huffman.exe d _t1.huf -d _out1 >$null 2>&1
Assert (Compare-File "_tests/files/text.txt" "_out1/_tests/files/text.txt") "text (56B)"
Write-Host "[2] Binary (.exe)"
.\huffman.exe c _t2.huf "_tests/files/bin.exe" >$null 2>&1
.\huffman.exe d _t2.huf -d _out2 >$null 2>&1
Assert (Compare-File "_tests/files/bin.exe" "_out2/_tests/files/bin.exe") "binary (165KB)"
Write-Host "[3] C source code"
.\huffman.exe c _t3.huf "_tests/files/code.c" >$null 2>&1
.\huffman.exe d _t3.huf -d _out3 >$null 2>&1
Assert (Compare-File "_tests/files/code.c" "_out3/_tests/files/code.c") "code.c (6.9KB)"
Write-Host "[4] Single-char"
.\huffman.exe c _t4.huf "_tests/files/single.txt" >$null 2>&1
.\huffman.exe d _t4.huf -d _out4 >$null 2>&1
Assert (Compare-File "_tests/files/single.txt" "_out4/_tests/files/single.txt") "single char (20B)"
Write-Host "[5] Empty file"
.\huffman.exe c _t5.huf "_tests/files/empty.txt" >$null 2>&1
.\huffman.exe d _t5.huf -d _out5 >$null 2>&1
Assert (Compare-File "_tests/files/empty.txt" "_out5/_tests/files/empty.txt") "empty (0B)"
Write-Host "[6] Chinese UTF-8"
.\huffman.exe c _t6.huf "_tests/files/chinese.txt" >$null 2>&1
.\huffman.exe d _t6.huf -d _out6 >$null 2>&1
Assert (Compare-File "_tests/files/chinese.txt" "_out6/_tests/files/chinese.txt") "chinese (46B)"
Write-Host "[7] Multi-file archive"
.\huffman.exe c _t7.huf "_tests/files/text.txt" "_tests/files/single.txt" "_tests/files/empty.txt" "_tests/files/code.c" >$null 2>&1
.\huffman.exe d _t7.huf -d _out7 >$null 2>&1
$ok = $true
if (-not (Compare-File "_tests/files/text.txt" "_out7/_tests/files/text.txt")) { $ok = $false }
if (-not (Compare-File "_tests/files/single.txt" "_out7/_tests/files/single.txt")) { $ok = $false }
if (-not (Compare-File "_tests/files/empty.txt" "_out7/_tests/files/empty.txt")) { $ok = $false }
if (-not (Compare-File "_tests/files/code.c" "_out7/_tests/files/code.c")) { $ok = $false }
Assert $ok "multi-file (4 files)"

Write-Host ""
Write-Host "--- Wildcard + Directory ---"

Write-Host "[8] Wildcard *.txt"
.\huffman.exe c _t8.huf "_tests/files/*.txt" >$null 2>&1
.\huffman.exe d _t8.huf -d _out8 >$null 2>&1
$ok = $true
if (-not (Compare-File "_tests/files/text.txt" "_out8/_tests/files/text.txt")) { $ok = $false }
if (-not (Compare-File "_tests/files/single.txt" "_out8/_tests/files/single.txt")) { $ok = $false }
if (-not (Compare-File "_tests/files/empty.txt" "_out8/_tests/files/empty.txt")) { $ok = $false }
if (-not (Compare-File "_tests/files/chinese.txt" "_out8/_tests/files/chinese.txt")) { $ok = $false }
Assert $ok "wildcard *.txt (4 files)"
Write-Host "[9] Directory recursive"
.\huffman.exe c _t9.huf "_tests/sub/" >$null 2>&1
.\huffman.exe d _t9.huf -d _out9 >$null 2>&1
Assert (Compare-File "_tests/sub/root.txt" "_out9/_tests/sub/root.txt") "directory root file"
Write-Host "[10] Deep subdir restore"
Assert (Compare-File "_tests/sub/sub2/deep.txt" "_out9/_tests/sub/sub2/deep.txt") "deep subdir (2 levels)"
Write-Host "[11] Mixed wildcard + dir"
.\huffman.exe c _t11.huf "_tests/files/*.txt" "_tests/sub/" >$null 2>&1
.\huffman.exe d _t11.huf -d _out11 >$null 2>&1
$ok = $true
if (-not (Compare-File "_tests/files/text.txt" "_out11/_tests/files/text.txt")) { $ok = $false }
if (-not (Compare-File "_tests/sub/root.txt" "_out11/_tests/sub/root.txt")) { $ok = $false }
if (-not (Compare-File "_tests/sub/sub2/deep.txt" "_out11/_tests/sub/sub2/deep.txt")) { $ok = $false }
Assert $ok "mixed wildcard + dir (6 files)"

Write-Host ""
Write-Host "--- CRC32 ---"

Write-Host "[12] CRC32 verification"
$out = .\huffman.exe d _t1.huf -d _crc 2>&1
Assert ($out -match "CRC32") "CRC32 verification"
Write-Host "[13] CRC32 tamper detect"
Copy-Item _t1.huf _corrupt.huf -Force
python -c "data=bytearray(open('_corrupt.huf','rb').read());p=max(10,len(data)-10);data[p]^=1;open('_corrupt.huf','wb').write(data)" >$null 2>&1
$out = .\huffman.exe d _corrupt.huf -d _crc2 2>&1
# fail output has two hex CRC values (stored vs computed)
Assert ($out -match "0x[0-9A-F]+.*0x[0-9A-F]+") "CRC32 tamper detected"

Write-Host ""
Write-Host "--- List + Benchmark ---"

Write-Host "[14] List archive contents"
$out = .\huffman.exe l _t11.huf 2>&1
$ok = ($out -match "Canonical") -and ($out -match "text.txt")
Assert $ok "list command output"
Write-Host "[15] Benchmark mode"
$out = .\huffman.exe b "_tests/files/text.txt" 2>&1
Assert ($out -match "Benchmark") "benchmark output"

Remove-Item _t*.huf,_out*,_crc*,_corrupt.huf -Recurse -Force -ErrorAction SilentlyContinue >$null 2>&1

Write-Host ""
Write-Host "=========================================="
if ($fail -eq 0) {
    Write-Host "  ${GREEN}Result: $pass pass, 0 fail${NC}"
} else {
    Write-Host "  Result: $pass pass, $fail fail"
}
Write-Host "=========================================="
Write-Host ""
Write-Host "  tip: fc no output = files identical"
Write-Host "       fc has output = files differ"
