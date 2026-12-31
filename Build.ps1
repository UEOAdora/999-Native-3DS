param(
 [switch]$Image,
 [switch]$Cia,
 [switch]$SplitCia,
 [string]$DataRoot="local/sdmc",
 [ValidateSet("jp","en")][string]$Voice="jp",
 [switch]$JourneyRun,
 [switch]$CaptureRun,
 [switch]$TestRun,
 [switch]$CinemaRun,
 [switch]$StoryCinemaRun,
 [switch]$FullRun,
 [switch]$StairsRun,
 [switch]$FaceRun,
 [switch]$HallRun,
 [switch]$WorldRun,
 [switch]$ReplayRun,
 [switch]$CampaignRun,
 [switch]$MatrixRun,
 [switch]$ResumeDoorTest,
 [switch]$Alternate,
 [switch]$Reimport,
 [switch]$SuperResolution,
 [switch]$Illustrated,
 [string]$Python,
 [string]$Zig
)
$ErrorActionPreference='Stop'
$oldVoice = $env:NATIVE999_VOICE
$oldHD = $env:NATIVE999_HD
$oldPinned = $env:NATIVE999_PINNED
Push-Location $PSScriptRoot
try {
 $env:PYTHONUTF8=1
 $Voice = $Voice.ToLowerInvariant()
 $env:NATIVE999_VOICE=$Voice
 $env:NATIVE999_HD = $null
 $env:NATIVE999_PINNED = $null
 $hdTag = 'none'
 if ($Illustrated) {
  $SuperResolution = $true
  $hdTag = (Get-FileHash -LiteralPath local/legacy-gen/checked.json).Hash.ToLowerInvariant()
  $env:NATIVE999_HD = $hdTag
 }
 if($SplitCia){$Cia=$true}
 if($Cia){$Image=$true}
 if (!$Python) {
  $Python = if (Test-Path .venv/Scripts/python.exe) { (Resolve-Path .venv/Scripts/python.exe).Path }
            elseif (Test-Path local/python.txt) { (Get-Content -Raw local/python.txt).Trim() }
            else { 'python' }
 }
 if (!$Zig) {
  $Zig = & $Python -c "import pathlib, ziglang; print(pathlib.Path(ziglang.__file__).with_name('zig.exe'))"
  if ($LASTEXITCODE -or !$Zig -or !(Test-Path -LiteralPath $Zig)) {
    throw 'Install requirements.txt or supply -Zig with the path to zig.exe.'
  }
 }
 $sd = @(Get-Item "local/azahar-*/user/sdmc" -ErrorAction SilentlyContinue)
 if ($sd.Count -ne 1) { throw 'Prepare one portable Azahar profile in local/azahar-*/user/sdmc.' }
 $sd = $sd[0].FullName
 $missing = @('stairs', 'm10a', 'a11b', 'b11b') | Where-Object { !(Test-Path -LiteralPath "$sd/native999-$_.bin") }
 $import = $Reimport -or $missing -or !(Test-Path local/assets.bin) -or !(Test-Path local/opening_ship_020.avi) -or !(Test-Path local/game.h) -or
    (Select-String -Quiet -SimpleMatch "{0,0,386,472,234,89}" -Path local/game.h) -or
    !(Select-String -Quiet -SimpleMatch "#define UI_BITMAP_STRIKES" -Path local/game.h) -or
    (Get-Item tools/save_layout.py).LastWriteTime -gt (Get-Item local/game.h).LastWriteTime -or
     !(Select-String -Quiet -SimpleMatch "#define REPLAY_M40A" -Path local/game.h) -or
     !(Select-String -Quiet -SimpleMatch "#define B11B_TAG" -Path local/game.h) -or
     !(Select-String -Quiet -SimpleMatch "#define DS_POINTER" -Path local/game.h)
 $voiceChanged = $false
 if(Test-Path local/speech.json){
  $cachedVoice = (Get-Content local/speech.json -Raw | ConvertFrom-Json).language
  if(!$cachedVoice){$cachedVoice="jp"}
  $voiceChanged = $cachedVoice -ne $Voice
 }
 if(Test-Path local/game.h){
  $compiledEnglish = Select-String -Quiet -SimpleMatch "#define VOICE_EN 1" -Path local/game.h
  if($compiledEnglish -ne ($Voice -eq 'en')){$import=$true}
 }
 if($Voice -eq 'en' -and (Test-Path local/pinned-art.json) -and !$Illustrated -and !$SuperResolution){
  throw "The pinned Japanese RomFS contains voice data. Use a separate local import for English."
 }
 foreach($kind in @("world","speech")){
  if(($kind -eq "speech" -and $voiceChanged) -or !(Test-Path "$sd/native999-$kind.bin") -or !(Test-Path "local/$kind.json")){
    & $Python tools/world_assets.py $kind
    if($LASTEXITCODE){ throw "Failed to import $kind" }
    $import=$true
  }
 }
 if($import -or !(Select-String -Quiet -SimpleMatch "#define CLOCK_HAS_ZERO 1" -Path local/game.h)){
  if(!(Test-Path local/reference/map2.png)){
   & $Python tools/reference.py
   if($LASTEXITCODE){throw 'DS reference capture failed'}
  }
  & $Python tools/import_game.py
  if($LASTEXITCODE){throw 'Import failed'}
 }
 if(!(Test-Path "$sd/native999-cinematics.bin") -or !(Test-Path local/cinematics.json)) {
   & $Python tools/story_movies.py
   if($LASTEXITCODE){throw "Campaign movie import failed"}
   $import=$true
 }
 if($Reimport -or !(Test-Path local/title.bin) -or !(Test-Path local/title-button.bin)){
  & $Python tools/reference.py --title
  if($LASTEXITCODE){throw 'NDS title import failed'}
 }
 if($import -or !(Test-Path local/supplement.h) -or !(Test-Path "$sd/native999-exhibits.bin") -or
   !(Select-String -Quiet -SimpleMatch '#define LEGACY_SR' -Path local/supplement.h) -or
   !(Select-String -Quiet -SimpleMatch '#define INSPECTION_POSE_COUNT' -Path local/supplement.h) -or
   !(Select-String -Quiet -SimpleMatch "// local-art $hdTag" -Path local/supplement.h) -or
   (Get-Item tools/legacy_pack.py).LastWriteTime -gt (Get-Item local/supplement.h).LastWriteTime -or
   (Get-Item tools/ds_item.py).LastWriteTime -gt (Get-Item local/supplement.h).LastWriteTime -or
   ($SuperResolution -and !(Select-String -Quiet -SimpleMatch '#define LEGACY_SR 1' -Path local/supplement.h)) -or
   (Get-Item local/title.bin).LastWriteTime -gt (Get-Item local/supplement.h).LastWriteTime -or
   (Get-Item tools/legacy_art.py).LastWriteTime -gt (Get-Item local/supplement.h).LastWriteTime -or
   (Get-Item tools/world_assets.py).LastWriteTime -gt (Get-Item local/supplement.h).LastWriteTime -or
   (Get-Item tools/extra.py).LastWriteTime -gt (Get-Item local/supplement.h).LastWriteTime -or
   (Get-Item tools/clue_art.py).LastWriteTime -gt (Get-Item local/supplement.h).LastWriteTime -or
   (Get-Item tools/scene_bank.py).LastWriteTime -gt (Get-Item local/supplement.h).LastWriteTime -or
   (Get-Item tools/objects_zh.txt).LastWriteTime -gt (Get-Item local/supplement.h).LastWriteTime -or
   (Get-Item tools/supplement.py).LastWriteTime -gt (Get-Item local/supplement.h).LastWriteTime -or
   (Get-Item local/campaign.json).LastWriteTime -gt (Get-Item local/supplement.h).LastWriteTime -or
   (Get-Item local/cinematics.json).LastWriteTime -gt (Get-Item local/supplement.h).LastWriteTime) {
   $oldSR = $env:NATIVE999_SR
   try {
    if($SuperResolution){$env:NATIVE999_SR='1'}
    & $Python tools/supplement.py
    if($LASTEXITCODE){throw "Campaign presentation import failed"}
   } finally { $env:NATIVE999_SR=$oldSR }
 }
 $video = "$sd/native999-a01-video.bin"
 $currentVideo = $false
 if(Test-Path -LiteralPath $video) {
  $stream = [IO.File]::OpenRead($video)
  try {
   $header = [byte[]]::new(8)
   $currentVideo = $stream.Read($header,0,8) -eq 8 -and [BitConverter]::ToUInt32($header,0) -in @(0x324d564e,0x334d564e) -and [BitConverter]::ToUInt32($header,4) -eq 30
  } finally { $stream.Dispose() }
 }
 if($import -or !$currentVideo){
  & $Python tools/cinema.py
  if($LASTEXITCODE){throw 'Video cache build failed'}
 }
 if(!(Test-Path local/reference/ds5786.png) -or !(Test-Path local/reference/dsHistory.png)){
  & $Python tools/reference.py
  if($LASTEXITCODE){throw 'NDS menu reference capture failed'}
 }
 $missingHud = @(2,4,37) | Where-Object {
  !(Test-Path "local/roomHUD/hud$_.bin") -or !(Test-Path "local/roomHUD/s$_.png")
 }
 $missingTools = @("calc","files","files2","lcd0","lcd1","lcd2","lcd3","lcd4","lcd5","lcd6","lcd7","lcd8","lcd9") | Where-Object {
  !(Test-Path "local/roomHUD/$_.png")
 }
 if($missingHud -or $missingTools){
  & $Python tools/reference.py --hud
  if($LASTEXITCODE){throw 'NDS investigation HUD capture failed'}
 }
 & $Python tools/room_hud.py
 if($LASTEXITCODE){throw 'NDS investigation HUD import failed'}
 if($SuperResolution){
  & $Python tools/art_catalog.py
  if($LASTEXITCODE){throw 'Local texture comparison failed'}
 }
 & $Python tools/menu_assets.py
 if($LASTEXITCODE){throw 'Menu font build failed'}
 & $Python tools/dsp_labels.py
 if($LASTEXITCODE){throw 'Audio prompt build failed'}
 if($FaceRun){$StairsRun=$true}
 if($StairsRun -and $HallRun){throw "Select one start point"}
 if($MatrixRun){$CampaignRun=$true}
 if($ReplayRun -or $CampaignRun){$WorldRun=$true}
 if($WorldRun){$TestRun=$true}
 if($HallRun -or $Alternate){$TestRun=$true}
 if($StairsRun){$FullRun=$true}
 if($StoryCinemaRun){$CinemaRun=$true}
 if($CinemaRun){$FullRun=$true}
 if($JourneyRun){$FullRun=$true}
 if($CaptureRun){$FullRun=$true}
 if($FullRun){$TestRun=$true}
 $flags=@(if($FullRun){'-DTEST_RUN';'-DFULL_RUN'}elseif($TestRun){'-DTEST_RUN'})
 if($Image){
  if($Reimport -or !(Test-Path local/title-demo.bin) -or !(Test-Path local/title_demo.h) -or
     (Get-Item tools/title_demo.py).LastWriteTime -gt (Get-Item local/title_demo.h).LastWriteTime){
   & $Python tools/reference.py --attract
   if($LASTEXITCODE){throw 'NDS title demo capture failed'}
  }
  if($Cia){
   if($TestRun){throw "CIA uses the playable build only"}
   $flags+="-DCIA_BUILD"
  }
  & $Python tools/resident.py
  if($LASTEXITCODE){throw 'Media partition failed'}
  if((Test-Path local/pinned-art.json) -and !$Illustrated -and !$SuperResolution){
   & $Python tools/pinned_art.py
   if($LASTEXITCODE){throw 'Pinned release assets failed validation'}
   $env:NATIVE999_PINNED = '1'
   $flags+='-DPINNED_ART'
  }
  if($SplitCia){
   & $Python tools/sd_pack.py $DataRoot
   if($LASTEXITCODE){throw "SD data assembly failed"}
   $flags+="-DSPLIT_CIA"
  }
  $flags+="-DIMAGE_BUILD"
 }
 if($JourneyRun){$flags+="-DJOURNEY_RUN"}
 if($CaptureRun){$flags+="-DCAPTURE_RUN"}
 if($FaceRun){$flags+="-DFACE_RUN"}
 if($StoryCinemaRun){$flags+="-DSTORY_CINEMA_RUN"}
 if($CinemaRun){$flags+='-DCINEMA_RUN'}
 if($CampaignRun){$flags+="-DCAMPAIGN_RUN"}
 if($MatrixRun){$flags+="-DMATRIX_RUN"}
 if($ReplayRun){$flags+="-DREPLAY_RUN"}
 if($WorldRun){$flags+="-DWORLD_RUN"; if($ResumeDoorTest){$flags+="-DRESUME_DOOR_TEST"}}
 if($HallRun){$flags+= '-DHALL_RUN'}
 if($Alternate){$flags+= '-DALT_ROUTE'}
 if($StairsRun){$flags+='-DSTAIRS_RUN'}
 $d='local/opt/devkitpro'
 $a="$d/devkitARM/arm-none-eabi"
 $g="$d/devkitARM/lib/gcc/arm-none-eabi/16.1.0/armv6k/fpu"
 $l="$a/lib/armv6k/fpu"
 $ld=Get-Content "$a/lib/3dsx.ld" -Raw
 $ld=$ld.Replace('data   PT_LOAD FLAGS(6)','tls PT_TLS FLAGS(4); data   PT_LOAD FLAGS(6)').Replace('.bss ALIGN(4)', '.bss ALIGN(8)')
 $ld=$ld -replace '(?s)(\.t(?:data|bss) : ALIGN\(4\).*?\} : data)','$1 :tls'
 $ld | Set-Content local/link.ld -Encoding ascii
& $Zig cc -target arm-freestanding-eabihf -mcpu=mpcore -marm -fno-pic -ffreestanding -D__3DS__ -DARM11 $flags -isystem "$a/include" -I "$d/libctru/include" -I "$d/portlibs/3ds/include" -Ilocal -O2 -ffunction-sections -fdata-sections -c src/main.c -o local/main.o
if($LASTEXITCODE){throw 'compile'}
& $Zig ld.lld -m armelf -T "local/link.ld" --emit-relocs --gc-sections "$l/3dsx_crt0.o" "$g/crti.o" "$g/crtbegin.o" local/main.o "$d/libctru/lib/libcitro2d.a" "$d/libctru/lib/libcitro3d.a" "$d/portlibs/3ds/lib/libturbojpeg.a" "$d/portlibs/3ds/lib/liblz4.a" "$d/portlibs/3ds/lib/libmbedcrypto.a" "$d/libctru/lib/libctru.a" "$l/libm.a" "$l/libc.a" "$l/libsysbase.a" "$g/libgcc.a" "$g/crtend.o" "$g/crtn.o" -o local/main.elf
if($LASTEXITCODE){throw 'link'}



 & $Python tools/pack.py
 if($LASTEXITCODE){throw 'Package failed'}
 $name=if($JourneyRun){"999-Journey.3dsx"}elseif($CampaignRun){'999-Campaign.3dsx'}elseif($StoryCinemaRun){'999-StoryCinema.3dsx'}elseif($ReplayRun){'999-Replay.3dsx'}elseif($WorldRun){if($Alternate){'999-World5.3dsx'}else{'999-World4.3dsx'}}elseif($CinemaRun){'999-Cinema.3dsx'}elseif($HallRun -and $FullRun){'999-Hall-FullRun.3dsx'}elseif($HallRun){'999-Hall-Test.3dsx'}elseif($StairsRun){'999-Stairs-FullRun.3dsx'}elseif($FullRun){'999-A01-FullRun.3dsx'}elseif($TestRun){'999-A01-Automated.3dsx'}else{'999-A01.3dsx'}
 if($CaptureRun){$name="999-Capture.3dsx"}
 if($FaceRun){$name="999-Faces.3dsx"}
 if($MatrixRun){$name="999-Matrix.3dsx"}
 if($SplitCia){
  & $Python tools/cia_pack.py --split
  if($LASTEXITCODE){throw 'Split CIA assembly failed'}
  $name='999-Split.cia'
 }elseif($Cia){
  & $Python tools/cia_pack.py
  if($LASTEXITCODE){throw 'CIA assembly failed'}
  $name='999-Native.cia'
 }elseif($Image){
  if(!$TestRun){$name="999-Standalone.3dsx"}
  & $Python tools/image_pack.py --output "local/$name"
  if($LASTEXITCODE){throw "Image assembly failed"}
 }else{Copy-Item local/999.3dsx "local/$name" -Force}
 Get-Item "local/$name" | Select-Object FullName,Length
}finally{ $env:NATIVE999_VOICE=$oldVoice; $env:NATIVE999_HD=$oldHD; $env:NATIVE999_PINNED=$oldPinned; Pop-Location }
