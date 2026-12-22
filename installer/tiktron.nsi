; TikTron by DarthPoti - instalador para Windows (NSIS) con la plantilla común CodePoti
; Copyright (C) 2026 DarthPoti
; SPDX-License-Identifier: GPL-3.0-or-later
;
; makensis -DVERSION=x.y.z -DPKG=<carpeta del paquete> -DOUTFILE=<exe> tiktron.nsi
; Instala en la carpeta nueva de OBS (C:\ProgramData\obs-studio\plugins\tiktron), válida en OBS 34;
; con OBS 30-32 deja además la copia que esas versiones buscan. Ver codepoti-instalador.nsh.

!define CP_ID     "tiktron"
!define CP_NOMBRE "TikTron"
!define CP_FRASE  "el plugin de OBS que convierte tus clips en vídeos verticales 9:16 con subtítulos automáticos"
!define CP_VOSK
!define CP_TERCEROS

!macro CP_ARCHIVOS_EXTRA
  File "${PKG}\obs-plugins\64bit\tiktron-render.exe"
!macroend
!macro CP_BORRAR_ANTIGUOS_EXTRA
  Delete "$R0\obs-plugins\64bit\tiktron-render.exe"
!macroend

!include "${__FILEDIR__}\codepoti-instalador.nsh"
