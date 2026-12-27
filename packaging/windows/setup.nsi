; Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
; SPDX-License-Identifier: GPL-3.0-or-later
;
; The installer of Elo for Windows, made by build.sh.
;
;   elo-vpn-V-windows-setup.exe            asks and installs
;   elo-vpn-V-windows-setup.exe /S         installs without asking
;   ... /S /UPDATE                         called by "elod update": the icon and the
;                                          window stay open and start again by themselves
;   uninstall.exe [/S] [/PURGE]            /PURGE also deletes the network and the friends
;
; Always in Program Files: the service runs as SYSTEM, so nobody without
; administrator rights may be able to change its files.
Unicode true
SetCompressor /SOLID lzma
!include MUI2.nsh
!include LogicLib.nsh
!include WinVer.nsh
!include x64.nsh
!include FileFunc.nsh

!define UNINSTALL "Software\Microsoft\Windows\CurrentVersion\Uninstall\Elo"
!define WM_QUIT_ELO 0x800B ; src/win/names.h

Name "Elo"
OutFile "${OUT}"
RequestExecutionLevel admin
ManifestDPIAware true
ManifestSupportedOS Win10
BrandingText " "
SetFont "Segoe UI" 9
ShowInstDetails nevershow
ShowUninstDetails nevershow
Var update
Var first

!define MUI_ICON "${MADE}/elo.ico"
!define MUI_UNICON "${MADE}/elo.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "${MADE}/side.bmp"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP "${MADE}/head.bmp"
!define MUI_HEADERIMAGE_UNBITMAP "${MADE}/head.bmp"
!define MUI_CUSTOMFUNCTION_GUIINIT front
!define MUI_WELCOMEPAGE_TITLE "$(TITLE)"
!define MUI_WELCOMEPAGE_TEXT "$(ABOUT)"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_TITLE "$(READY)"
!define MUI_FINISHPAGE_TEXT "$(READY_TEXT)"
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "$(OPEN)"
!define MUI_FINISHPAGE_RUN_FUNCTION open
!define MUI_FINISHPAGE_SHOWREADME ""
!define MUI_FINISHPAGE_SHOWREADME_TEXT "$(DESKTOP_ICON)"
!define MUI_FINISHPAGE_SHOWREADME_FUNCTION desktop
!define MUI_FINISHPAGE_NOREBOOTSUPPORT
!insertmacro MUI_PAGE_FINISH
UninstPage custom un.ask un.asked
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "PortugueseBR"
!define EN ${LANG_ENGLISH}
!define PT ${LANG_PORTUGUESEBR}
LangString TITLE ${EN} "Elo ${VERSION}"
LangString TITLE ${PT} "Elo ${VERSION}"
LangString ABOUT ${EN} "A private network between you and your friends. Their PCs and yours see each other as if they were in the same room, for games, files and anything else.$\r$\n$\r$\nThe connection goes straight from PC to PC and is encrypted from end to end. There is no account and no server in the middle.$\r$\n$\r$\nElo only runs while it is open."
LangString ABOUT ${PT} "Uma rede privada entre você e os seus amigos. O PC deles e o seu se enxergam como se estivessem na mesma sala, para jogos, arquivos e o que mais quiser.$\r$\n$\r$\nA conexão vai direto de um PC para o outro e é criptografada de ponta a ponta. Não tem conta nem servidor no meio.$\r$\n$\r$\nO Elo só funciona enquanto está aberto."
LangString READY ${EN} "Elo is installed"
LangString READY ${PT} "O Elo está instalado"
LangString READY_TEXT ${EN} "It stays next to the clock. Create a network and invite your friends, or press Join to get into the one of a friend."
LangString READY_TEXT ${PT} "Ele fica ao lado do relógio. Crie uma rede e convide seus amigos, ou clique em Entrar para participar da rede de um amigo."
LangString OPEN ${EN} "Open Elo now"
LangString OPEN ${PT} "Abrir o Elo agora"
LangString DESKTOP_ICON ${EN} "Put an icon on the desktop"
LangString DESKTOP_ICON ${PT} "Colocar um ícone na área de trabalho"
LangString OLD ${EN} "Elo needs Windows 10 version 1809 or newer, or Windows 11."
LangString OLD ${PT} "O Elo precisa do Windows 10 versão 1809 ou mais novo, ou do Windows 11."
LangString ARM ${EN} "Elo does not have a version for Windows on ARM processors yet."
LangString ARM ${PT} "O Elo ainda não tem versão para Windows em processadores ARM."
LangString ALREADY ${EN} "The installer of Elo is already open."
LangString ALREADY ${PT} "O instalador do Elo já está aberto."
LangString FAILED ${EN} "Elo could not be installed, and nothing was changed.$\r$\n$\r$\n$0"
LangString FAILED ${PT} "Não foi possível instalar o Elo, e nada foi mudado.$\r$\n$\r$\n$0"
LangString BUSY ${EN} "Its files cannot be written. Restart Windows and try again."
LangString BUSY ${PT} "Os arquivos dele não podem ser gravados. Reinicie o Windows e tente de novo."
LangString BARRED ${EN} "The antivirus of this PC removed one of its files. This can happen by mistake while a version is still new. Try again in a few hours."
LangString BARRED ${PT} "O antivírus deste PC removeu um dos arquivos dele. Isso pode acontecer por engano enquanto a versão ainda é nova. Tente de novo daqui a algumas horas."
LangString REMOVE ${EN} "Uninstall Elo"
LangString REMOVE ${PT} "Desinstalar o Elo"
LangString REMOVE_TEXT ${EN} "Elo and its network card will be removed from this PC."
LangString REMOVE_TEXT ${PT} "O Elo e a placa de rede dele serão removidos deste PC."
LangString PURGE ${EN} "Also delete my network, my friends and the identity of this PC"
LangString PURGE ${PT} "Apagar também a minha rede, os meus amigos e a identidade deste PC"

VIProductVersion "${VERSION}.0"
VIFileVersion "${VERSION}.0"
!macro info key value
  VIAddVersionKey /LANG=${LANG_ENGLISH} "${key}" "${value}"
!macroend
!insertmacro info ProductName "Elo"
!insertmacro info ProductVersion "${VERSION}"
!insertmacro info FileVersion "${VERSION}"
!insertmacro info FileDescription "Elo installer"
!insertmacro info CompanyName "Kxinha"
!insertmacro info LegalCopyright "Copyright (C) 2026 Kxinha, GPL-3.0-or-later, github.com/Kxinha/Elo-VPN"
!insertmacro info OriginalFilename "elo-vpn-${VERSION}-windows-setup.exe"

; ---------------------------------------------------------------- both ways
!macro shared un
Function ${un}place
  SetShellVarContext all
  ${If} ${RunningX64}
    SetRegView 64
    StrCpy $INSTDIR "$PROGRAMFILES64\Elo"
  ${Else}
    StrCpy $INSTDIR "$PROGRAMFILES\Elo"
  ${EndIf}
FunctionEnd
; asks the icon to close everything, and waits
Function ${un}close
  FindWindow $1 "EloTray"
  ${If} $1 <> 0
    System::Call 'user32::GetWindowThreadProcessId(p r1, *i .r2)'
    System::Call 'kernel32::OpenProcess(i 0x100000, i 0, i r2) p .r3'
    System::Call 'user32::PostMessageW(p r1, i ${WM_QUIT_ELO}, p 0, p 0)'
    ${If} $3 <> 0
      System::Call 'kernel32::WaitForSingleObject(p r3, i 10000)'
      System::Call 'kernel32::CloseHandle(p r3)'
    ${EndIf}
  ${EndIf}
FunctionEnd
!macroend
!insertmacro shared ""
!insertmacro shared "un."

; ----------------------------------------------------------------- install
!macro stop code text
  MessageBox MB_OK|MB_ICONSTOP "${text}" /SD IDOK
  SetErrorLevel ${code}
  Quit
!macroend
Function .onInit
  ${IfNot} ${AtLeastBuild} 17763
    !insertmacro stop 4 "$(OLD)"
  ${EndIf}
  ${If} ${IsNativeARM64}
    !insertmacro stop 4 "$(ARM)"
  ${EndIf}
  System::Call 'kernel32::CreateMutexW(p 0, i 1, w "Global\EloSetup") p .r1 ?e'
  Pop $0
  ${If} $0 = 183
    !insertmacro stop 5 "$(ALREADY)"
  ${EndIf}
  Call place
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/UPDATE" $1
  ${IfNot} ${Errors}
    StrCpy $update 1
  ${EndIf}
FunctionEnd

Function front
  BringToFront
FunctionEnd

!macro each what
  !insertmacro ${what} elod.exe
  !insertmacro ${what} elo.exe
  !insertmacro ${what} elo-window.exe
  !insertmacro ${what} elo-media.exe
  !insertmacro ${what} wintun.dll
!macroend
; A program that is running cannot be replaced, but it can change its name.
; $R0 is the first number whose names are free.
!macro clean name
  Delete "$INSTDIR\${name}.$R0.old"
  ${If} ${FileExists} "$INSTDIR\${name}.$R0.old"
    StrCpy $R1 1
  ${EndIf}
!macroend
!macro aside name
  ${If} ${FileExists} "$INSTDIR\${name}"
    Rename "$INSTDIR\${name}" "$INSTDIR\${name}.$R0.old"
  ${EndIf}
!macroend
!macro back name
  ${If} ${FileExists} "$INSTDIR\${name}.$R0.old"
    Delete "$INSTDIR\${name}"
    ${If} ${FileExists} "$INSTDIR\${name}" ; the new one is already running
      Rename "$INSTDIR\${name}" "$INSTDIR\${name}.$R0.new.old"
    ${EndIf}
    Rename "$INSTDIR\${name}.$R0.old" "$INSTDIR\${name}"
  ${EndIf}
!macroend
!macro there name
  ${IfNot} ${FileExists} "$INSTDIR\${name}"
    StrCpy $R3 9 ; ELO_BARRED in src/win/names.h
  ${EndIf}
!macroend
; an antivirus may have taken one of the new files away
!macro check
  !insertmacro each there
  ${If} $R3 = 9
    StrCpy $0 "$(BARRED)"
    Goto undo
  ${EndIf}
!macroend
!macro drop name
  Delete "$INSTDIR\${name}"
!macroend
!macro programs arch
  File "${FILES}/${arch}/elod.exe"
  File "${FILES}/${arch}/elo.exe"
  File "${FILES}/${arch}/elo-window.exe"
  File "${FILES}/${arch}/elo-media.exe"
  File "${FILES}/${arch}/wintun.dll"
!macroend

Section
  ${If} $update <> 1
    Call close
  ${EndIf}
  SetOutPath $INSTDIR
  ${ForEach} $R0 1 20 + 1
    StrCpy $R1 0
    !insertmacro each clean
    ${If} $R1 = 0
      ${Break}
    ${EndIf}
  ${Next}
  StrCpy $first 1
  ${If} ${FileExists} "$INSTDIR\elod.exe"
    StrCpy $first 0
  ${EndIf}
  ClearErrors
  !insertmacro each aside
  StrCpy $R3 3 ; what the installer ends with when it fails
  SetOverwrite try
  ${If} ${RunningX64}
    !insertmacro programs x86_64
  ${Else}
    !insertmacro programs i686
  ${EndIf}
  ${If} ${Errors}
    StrCpy $0 "$(BUSY)"
    Goto undo
  ${EndIf}
  !insertmacro check ; before the service stops: the old one deletes *.old when it ends
  ; the service, the menu entry and the private folder for the keys
  nsExec::ExecToStack '"$INSTDIR\elod.exe" install'
  Pop $1
  Pop $0
  !insertmacro check
  ${If} $1 != "0" ; or "error", when it did not even start
    Goto undo
  ${EndIf}
  File "${FILES}/licenses.txt"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  WriteRegStr HKLM "${UNINSTALL}" "DisplayName" "Elo"
  WriteRegStr HKLM "${UNINSTALL}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINSTALL}" "DisplayIcon" "$INSTDIR\elo.exe"
  WriteRegStr HKLM "${UNINSTALL}" "Publisher" "Kxinha"
  WriteRegStr HKLM "${UNINSTALL}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINSTALL}" "URLInfoAbout" "https://github.com/Kxinha/Elo-VPN"
  WriteRegStr HKLM "${UNINSTALL}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKLM "${UNINSTALL}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKLM "${UNINSTALL}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINSTALL}" "NoRepair" 1
  ${GetSize} "$INSTDIR" "/M=*.exe /S=0K /G=0" $1 $2 $3
  WriteRegDWORD HKLM "${UNINSTALL}" "EstimatedSize" $1
  Delete "$INSTDIR\*.old" ; what is still running goes the next time the service starts
  Return
undo:
  ${If} $first = 1
    nsExec::Exec '"$INSTDIR\elod.exe" uninstall'
    Pop $1
    !insertmacro each drop
    RMDir "$INSTDIR\Data" ; only when there is nothing in it
    SetOutPath $TEMP
    RMDir "$INSTDIR"
  ${Else}
    !insertmacro each back
    nsExec::Exec '"$INSTDIR\elod.exe" install'
    Pop $1
  ${EndIf}
  !insertmacro stop $R3 "$(FAILED)"
SectionEnd

Function open ; as the person, not as administrator: Explorer starts it
  Exec '"$WINDIR\explorer.exe" "$INSTDIR\elo.exe"'
FunctionEnd
Function desktop
  CreateShortcut "$DESKTOP\Elo.lnk" "$INSTDIR\elo.exe"
FunctionEnd

; --------------------------------------------------------------- uninstall
Var purge
Var box
Function un.onInit
  Call un.place
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/PURGE" $1
  ${IfNot} ${Errors}
    StrCpy $purge 1
  ${EndIf}
FunctionEnd
Function un.ask
  !insertmacro MUI_HEADER_TEXT "$(REMOVE)" "$(REMOVE_TEXT)"
  nsDialogs::Create 1018
  Pop $0
  ${NSD_CreateCheckbox} 0 0 100% 24u "$(PURGE)"
  Pop $box
  GetDlgItem $0 $HWNDPARENT 1
  SendMessage $0 ${WM_SETTEXT} 0 "STR:$(^UninstallBtn)"
  nsDialogs::Show
FunctionEnd
Function un.asked
  ${NSD_GetState} $box $purge
FunctionEnd
; Elo may be open on the screen of another person. It closes when the service
; is gone; if not, the file gets a name that a new Elo does not use, and goes
; when Windows starts again.
!macro remove name
  ${For} $R0 1 20
    Delete "$INSTDIR\${name}"
    ${IfNot} ${FileExists} "$INSTDIR\${name}"
      ${Break}
    ${EndIf}
    Sleep 150
  ${Next}
  ${If} ${FileExists} "$INSTDIR\${name}"
    GetTempFileName $1 "$INSTDIR"
    Delete $1
    Rename "$INSTDIR\${name}" "$1.old"
    Delete /REBOOTOK "$1.old"
  ${EndIf}
!macroend
Section Uninstall
  Call un.close
  StrCpy $1 ""
  ${If} $purge = 1
    StrCpy $1 " purge"
  ${EndIf}
  nsExec::Exec '"$INSTDIR\elod.exe" uninstall$1'
  Pop $0
  !insertmacro each remove
  Delete /REBOOTOK "$INSTDIR\*.old"
  Delete "$INSTDIR\licenses.txt"
  Delete "$INSTDIR\uninstall.exe"
  Delete "$DESKTOP\Elo.lnk"
  RMDir /r "$INSTDIR\Data\update"
  ${If} $purge = 1
    RMDir /r "$INSTDIR\Data"
  ${Else}
    Delete "$INSTDIR\Data\log.txt"
    Delete "$INSTDIR\Data\log.old.txt"
    RMDir "$INSTDIR\Data" ; only when there is nothing in it
  ${EndIf}
  RMDir "$INSTDIR"
  ${If} ${RebootFlag}
    RMDir /REBOOTOK "$INSTDIR"
  ${EndIf}
  DeleteRegKey HKLM "${UNINSTALL}"
SectionEnd
