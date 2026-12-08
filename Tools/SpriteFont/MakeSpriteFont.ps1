<#
文字の絵（スプライトフォント）の png を作る。文字の一覧のファイルにある字を、マス目に 1 字ずつ、白い字に薄い黒の縁取りで並べる。
ゲームでは SpriteFont 部品が、この png と「字の並び」（glyphs）を使って文を描く。

  powershell -ExecutionPolicy Bypass -File Tools/SpriteFont/MakeSpriteFont.ps1 `
      -CharsFile Tools/SpriteFont/TutorialFont.chars.txt -Out Assets/UI/Tutorial/TutorialFont.png `
      -FontFile <ZenAntiqueSoft-Regular.ttf の場所>

出力：png と、字の並び（一覧のファイルの .chars.txt を .glyphs.txt に替えた所）と、半角の字の幅（.widths.txt）。
字の並びをシーンの SpriteFont.glyphs に、半角の字の幅を SpriteFont.narrowWidths に貼る（ゲームはこの順で png を引き、
半角の英字・記号はこの幅で並べる。数字はタイムが揺れないよう、いつも narrowAdvance で並べる）。
半角の英数字と記号（空白〜~）はいつも先頭に入る。一覧の字はその後に、初めて出た順で並ぶ（重なりと # で始まる行は除く）。
最後の字の次のマスは白い四角、その次は縁へ透ける白い楕円（四角や文の後ろの影に使う）。
ゲームの字体は Zen Antique Soft（Google Fonts、SIL Open Font License。https://github.com/google/fonts の
ofl/zenantiquesoft/ZenAntiqueSoft-Regular.ttf）。ttf はリポジトリに入れないので、取ってきて -FontFile に場所を渡す。
-FontFile を渡さなければ、Windows に入っている字体（-FontFamily、既定は Noto Serif JP Medium）で作る。
#>
param(
    [Parameter(Mandatory = $true)][string]$CharsFile,
    [Parameter(Mandatory = $true)][string]$Out,
    [string]$FontFile = "",
    [string]$FontFamily = "Noto Serif JP Medium",
    [switch]$Bold,
    [int]$Cell = 64,
    [int]$Columns = 32,
    [double]$EmScale = 0.78,
    [double]$Outline = 2.0,
    [double]$OutlineAlpha = 0.6
)

Add-Type -AssemblyName System.Drawing

$text = [System.IO.File]::ReadAllText((Resolve-Path $CharsFile), [System.Text.Encoding]::UTF8)
$glyphs = New-Object System.Collections.Generic.List[string]
$seen = @{}
for ($c = 0x20; $c -le 0x7E; $c++) {
    $s = [string][char]$c
    $glyphs.Add($s); $seen[$s] = $true
}
foreach ($line in ($text -split "`r?`n")) {
    if ($line.StartsWith("#")) { continue }
    foreach ($ch in $line.ToCharArray()) {
        $s = [string]$ch
        if ([char]::IsControl($ch) -or [char]::IsSurrogate($ch)) { continue }
        if ($seen.ContainsKey($s)) { continue }
        $glyphs.Add($s); $seen[$s] = $true
    }
}

# 字の後ろに、白で塗りつぶしたマスと、縁の透ける楕円のマスを置く（ゲームが四角や影を描くのに使う）。
$rows = [int][Math]::Ceiling(($glyphs.Count + 2) / $Columns)
$bitmap = [System.Drawing.Bitmap]::new([int]($Columns * $Cell), [int]($rows * $Cell), [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
$graphics.Clear([System.Drawing.Color]::FromArgb(0, 0, 0, 0))
$graphics.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$graphics.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality

if ($FontFile -ne "") {
    $collection = New-Object System.Drawing.Text.PrivateFontCollection
    $collection.AddFontFile((Resolve-Path $FontFile).Path)
    $family = $collection.Families[0]
} else {
    $family = New-Object System.Drawing.FontFamily $FontFamily
}
$style = if ($Bold) { [System.Drawing.FontStyle]::Bold } else { [System.Drawing.FontStyle]::Regular }
if (-not $family.IsStyleAvailable($style)) { $style = [System.Drawing.FontStyle]::Regular }
$format = New-Object System.Drawing.StringFormat
$format.Alignment = [System.Drawing.StringAlignment]::Center
$format.LineAlignment = [System.Drawing.StringAlignment]::Center
$pen = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb([int](255 * $OutlineAlpha), 0, 0, 0)), ([single](2.0 * $Outline))
$pen.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
$fill = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::White)
$em = [single]($Cell * $EmScale)
# 半角（空白〜~）の字の、縁取りを含めた幅（字の大きさに対する割合）。空白は 0（ゲームは narrowAdvance で送る）。
$widths = New-Object System.Collections.Generic.List[string]

for ($i = 0; $i -lt $glyphs.Count; $i++) {
    $x = ($i % $Columns) * $Cell
    $y = [int][Math]::Floor($i / $Columns) * $Cell
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $rect = New-Object System.Drawing.RectangleF ([single]$x), ([single]$y), ([single]$Cell), ([single]$Cell)
    $path.AddString($glyphs[$i], $family, [int]$style, $em, $rect, $format)
    if ($i -lt 95) {
        $bounds = $path.GetBounds()
        $width = if ($bounds.Width -gt 0) { ($bounds.Width + 2.0 * $Outline) / $em } else { 0.0 }
        $widths.Add(([double]$width).ToString("0.000", [System.Globalization.CultureInfo]::InvariantCulture))
    }
    if ($Outline -gt 0) { $graphics.DrawPath($pen, $path) }
    $graphics.FillPath($fill, $path)
    $path.Dispose()
}
$solid = $glyphs.Count
$graphics.FillRectangle($fill, ($solid % $Columns) * $Cell, [int][Math]::Floor($solid / $Columns) * $Cell, $Cell, $Cell)
# その次のマスは、真ん中が白く縁へ向かって透ける楕円（文の後ろの、縁のぼけた影に使う）。
$soft = $glyphs.Count + 1
$ellipse = New-Object System.Drawing.Drawing2D.GraphicsPath
$ellipse.AddEllipse(($soft % $Columns) * $Cell, [int][Math]::Floor($soft / $Columns) * $Cell, $Cell, $Cell)
$gradient = New-Object System.Drawing.Drawing2D.PathGradientBrush $ellipse
$gradient.CenterColor = [System.Drawing.Color]::White
# 真ん中の濃い所を広くし（縦横の半分）、縁の近くで透けていく。
$gradient.FocusScales = New-Object System.Drawing.PointF 0.55, 0.45
$gradient.SurroundColors = [System.Drawing.Color[]]@([System.Drawing.Color]::FromArgb(0, 255, 255, 255))
$graphics.FillPath($gradient, $ellipse)

$outPath = [System.IO.Path]::GetFullPath($Out)
[System.IO.Directory]::CreateDirectory([System.IO.Path]::GetDirectoryName($outPath)) | Out-Null
$bitmap.Save($outPath, [System.Drawing.Imaging.ImageFormat]::Png)
$graphics.Dispose(); $bitmap.Dispose()

$joined = [string]::Join("", $glyphs)
$utf8 = New-Object System.Text.UTF8Encoding $false
$charsPath = (Resolve-Path $CharsFile).Path
$glyphsPath = if ($charsPath -match "\.chars\.txt$") { $charsPath -replace "\.chars\.txt$", ".glyphs.txt" } else { $charsPath + ".glyphs.txt" }
[System.IO.File]::WriteAllText($glyphsPath, $joined, $utf8)
$widthsPath = $glyphsPath -replace "\.glyphs\.txt$", ".widths.txt"
[System.IO.File]::WriteAllText($widthsPath, [string]::Join(" ", $widths), $utf8)
Write-Output ("glyphs={0} columns={1} rows={2} cell={3}" -f $glyphs.Count, $Columns, $rows, $Cell)
