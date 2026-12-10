@echo off
rem to_handheld_video.bat: makes videos the RG280V's Media screen plays (MPEG-1 at 320 x 240, 25 pictures a
rem second, MP2 sound at 32 kHz). Needs ffmpeg (https://ffmpeg.org) on the PATH.
rem Drag video files onto this file, or: to_handheld_video.bat film.mp4
rem Each makes a .mpg next to it; copy those anywhere on the handheld's storage card.
:next
if "%~1"=="" goto done
ffmpeg -hide_banner -loglevel error -y -i "%~1" -vf "scale=320:240:force_original_aspect_ratio=decrease,pad=320:240:(ow-iw)/2:(oh-ih)/2,setsar=1" -c:v mpeg1video -b:v 1000k -maxrate 1500k -bufsize 1000k -r 25 -g 25 -c:a mp2 -b:a 160k -ar 32000 -ac 2 -f mpeg "%~dpn1.mpg" && echo made %~dpn1.mpg
shift
goto next
:done
pause
