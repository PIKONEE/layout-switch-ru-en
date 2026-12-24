Add-Type -AssemblyName System.Drawing
$pngs=@(); $sizes=16,20,24,32,48,64
foreach($s in $sizes){
 $b=New-Object Drawing.Bitmap $s,$s; $g=[Drawing.Graphics]::FromImage($b); $g.SmoothingMode='AntiAlias'; $g.TextRenderingHint='AntiAliasGridFit'
 $r=[single]($s*0.44); $p=New-Object Drawing.Drawing2D.GraphicsPath; $w=$s-1
 $p.AddArc(0,0,$r,$r,180,90);$p.AddArc($w-$r,0,$r,$r,270,90);$p.AddArc($w-$r,$w-$r,$r,$r,0,90);$p.AddArc(0,$w-$r,$r,$r,90,90);$p.CloseFigure()
 $g.FillPath((New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(37,99,235))),$p)
 $f=New-Object Drawing.Font 'Segoe UI',([single]($s*0.72)),([Drawing.FontStyle]::Bold),([Drawing.GraphicsUnit]::Pixel)
 $sf=New-Object Drawing.StringFormat; $sf.Alignment='Center'; $sf.LineAlignment='Center'
 $g.DrawString([string][char]0x42F,$f,[Drawing.Brushes]::White,(New-Object Drawing.RectangleF 0,0,$s,$s),$sf)
 $m=New-Object IO.MemoryStream; $b.Save($m,[Drawing.Imaging.ImageFormat]::Png); $pngs+=,$m.ToArray()
}
$o=New-Object IO.MemoryStream; $w=New-Object IO.BinaryWriter $o
$w.Write([uint16]0);$w.Write([uint16]1);$w.Write([uint16]$sizes.Count); $off=6+16*$sizes.Count
for($i=0;$i -lt $sizes.Count;$i++){ $w.Write([byte]$sizes[$i]);$w.Write([byte]$sizes[$i]);$w.Write([uint16]0);$w.Write([uint16]1);$w.Write([uint16]32);$w.Write([uint32]$pngs[$i].Length);$w.Write([uint32]$off);$off+=$pngs[$i].Length }
$pngs|%{$w.Write([byte[]]$_)}; [IO.File]::WriteAllBytes("$PSScriptRoot\app.ico",$o.ToArray())
