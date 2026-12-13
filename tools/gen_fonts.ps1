$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot
$OutDir = Join-Path $Root "User\Gui\fonts"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

$CnRegular = "C:\Windows\Fonts\Noto Sans SC Medium (TrueType).otf"
$CnBold    = "C:\Windows\Fonts\Noto Sans SC Bold (TrueType).otf"
$NumFont   = "C:\Windows\Fonts\bahnschrift.ttf"
$LvglDir = Join-Path $Root "Middlewares\Third_Party\lvgl"
$IconFont = Join-Path $LvglDir "scripts\built_in_font\FontAwesome5-Solid+Brands+Regular.woff"

function Invoke-FontConverter {
    npx.cmd --yes lv_font_conv@1.5.3 @args
    if ($LASTEXITCODE -ne 0) { throw "lv_font_conv failed ($LASTEXITCODE)" }
}

function To-Range([string]$text, [string]$asciiRange) {
    $chars = ($text.ToCharArray() | Where-Object { [int]$_ -ge 0x80 } | Sort-Object -Unique)
    $r = ($chars | ForEach-Object { "0x{0:X4}" -f [int]$_ }) -join ","
    if ($r) { return "$asciiRange,$r" }
    return $asciiRange
}

# Scan all User/Gui/*.c strings for full 12px glyph set
$AllGuiText = @"
°·~✓−＋●…：，。？、（）/
"@
$GuiDir = Join-Path $Root "User\Gui"
Get-ChildItem -Path $GuiDir -Filter "*.c" | ForEach-Object {
    $AllGuiText += [IO.File]::ReadAllText($_.FullName, [Text.UTF8Encoding]::new($false))
}

# Keep only icons actually used by the UI, using the bundled LVGL symbol map.
$SymbolDefs = [IO.File]::ReadAllText((Join-Path $LvglDir "src\font\lv_symbol_def.h"))
$Icons = [regex]::Matches($AllGuiText, '\bLV_SYMBOL_[A-Z0-9_]+\b').Value | Sort-Object -Unique
$IconRange = ($Icons | ForEach-Object {
    if ($SymbolDefs -notmatch "(?m)^#define\s+$_\s+[^\r\n]+?0x([0-9A-Fa-f]+)") {
        throw "Missing LVGL symbol code for $_"
    }
    "0x" + $Matches[1]
}) -join ","

# 14px subset: badges, modal titles, buttons, rollers, status overlays
$Text14 = @"
优良偏高超标预热中离线取消保存确定保存中…已保存到失败时间已更新
报警阈值从站地址波特率日志输出等级自动息屏永不息屏秒
设置日期时间状态固件升级恢复默认重启设备正在下载校验升级失败
第点−＋°·~✓
"@

# 16px subset: page headers & splash title only
$Text16 = "设置设备信息触摸屏校准环境监测终端"

$Range12 = To-Range $AllGuiText "0x20-0x7E"
$Range14 = To-Range $Text14     "0x20-0x7E"
$Range16 = To-Range $Text16     "0x20,0x3A"

Write-Host "Generating compressed gui_font_cn_12.c..."
Invoke-FontConverter --no-kerning --bpp 4 --size 12 --font $CnRegular -r $Range12 --format lvgl --lv-include "lvgl.h" -o (Join-Path $OutDir "gui_font_cn_12.c")

Write-Host "Generating compressed gui_font_cn_14.c..."
Invoke-FontConverter --no-kerning --bpp 4 --size 14 --font $CnRegular -r $Range14 --font $IconFont -r $IconRange --format lvgl --lv-include "lvgl.h" -o (Join-Path $OutDir "gui_font_cn_14.c")

Write-Host "Generating compressed gui_font_cn_16.c..."
Invoke-FontConverter --bpp 4 --size 16 --font $CnBold -r $Range16 --format lvgl --lv-include "lvgl.h" -o (Join-Path $OutDir "gui_font_cn_16.c")

$NumRange = "0x20,0x25,0x2B,0x2D,0x2E,0x30-0x3A,0xB0"
Write-Host "Generating gui_font_num_22.c..."
Invoke-FontConverter --no-compress --bpp 4 --size 22 --font $NumFont -r $NumRange --format lvgl --lv-include "lvgl.h" -o (Join-Path $OutDir "gui_font_num_22.c")

Write-Host "Generating gui_font_num_34.c..."
Invoke-FontConverter --no-compress --bpp 4 --size 34 --font $NumFont -r $NumRange --format lvgl --lv-include "lvgl.h" -o (Join-Path $OutDir "gui_font_num_34.c")

Get-ChildItem $OutDir -Filter "*.c" | Select-Object Name,Length
