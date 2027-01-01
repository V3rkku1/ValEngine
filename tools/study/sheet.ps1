# Puts the images of a test run side by side, with their names, to look at a whole sequence at once.
#   powershell -ExecutionPolicy Bypass -File tools/study/sheet.ps1 <folder> <output.jpg> [columns] [width of each] [names]
param($dir,$out,$cols=2,$w=960,[string]$only='q*.png')
Add-Type -AssemblyName System.Drawing
$f=Get-ChildItem $dir -Filter $only | Sort-Object {[int]($_.BaseName -replace '\D','0')}
$i0=[Drawing.Image]::FromFile($f[0].FullName); $h=[int]($w*$i0.Height/$i0.Width); $i0.Dispose()
$b=New-Object Drawing.Bitmap ($w*$cols),($h*[math]::Ceiling($f.Count/$cols)); $g=[Drawing.Graphics]::FromImage($b); $g.InterpolationMode='HighQualityBicubic'
$k=0; foreach($x in $f){$i=[Drawing.Image]::FromFile($x.FullName); $g.DrawImage($i,($k%$cols)*$w,[math]::Floor($k/$cols)*$h,$w,$h); $g.DrawString($x.BaseName,(New-Object Drawing.Font 'Arial',16),[Drawing.Brushes]::Red,($k%$cols)*$w+4,[math]::Floor($k/$cols)*$h+4); $i.Dispose(); $k++}
$b.Save($out,[Drawing.Imaging.ImageFormat]::Jpeg)
