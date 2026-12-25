; The Windows installer. See installer/build.sh.
; With RECORDINGS, it also installs the recordings in the plugin's Resources and their licence.
; Needs: VERSION (0.1.0-alpha.1), VERSION_NUMBER (0.1.0.1), PLUGIN (the Nebula.vst3 folder), LICENCES, MANUAL (its folder), OUTPUT.
Unicode true
Target amd64-unicode
SetCompressor /SOLID lzma
ManifestDPIAware true
RequestExecutionLevel admin

!include MUI2.nsh
!include LogicLib.nsh
!include WinVer.nsh
!include FileFunc.nsh

!define PUBLISHER "ORBITAL SYSTEM"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\OrbitalSystemNebula"
!define BINARY "Contents\x86_64-win\Nebula.vst3"
!define RESOURCES "$COMMONFILES64\VST3\Nebula.vst3\Contents\Resources"

Name "Nebula ${VERSION}"
BrandingText "${PUBLISHER}"
OutFile "${OUTPUT}"
; Holds the uninstaller and the licences. The plugin itself always goes to the VST3 folder every DAW scans.
InstallDir "$PROGRAMFILES64\${PUBLISHER}\Nebula"

VIProductVersion "${VERSION_NUMBER}"
VIAddVersionKey "ProductName" "Nebula"
VIAddVersionKey "CompanyName" "${PUBLISHER}"
VIAddVersionKey "FileDescription" "Nebula installer"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "${PUBLISHER}"

!define MUI_ICON "nebula.ico"
!define MUI_UNICON "nebula.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "side.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "side.bmp"
!define MUI_ABORTWARNING

!define MUI_WELCOMEPAGE_TITLE "Nebula ${VERSION}"
!define MUI_WELCOMEPAGE_TEXT "$(WelcomeText)"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${LICENCES}/LICENSE.txt"
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_TEXT "$(FinishText)"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "French"

LangString WelcomeText ${LANG_ENGLISH} "This installs Nebula, a granular audio effect, as a 64-bit VST3 plugin.$\r$\n$\r$\nClose your DAW first.$\r$\n$\r$\nThis is an alpha version. Its sound and settings can still change, so keep a copy of the projects that matter to you."
LangString WelcomeText ${LANG_FRENCH} "Ce programme installe Nebula, un effet audio granulaire, en plugin VST3 64 bits.$\r$\n$\r$\nFermez d'abord votre DAW.$\r$\n$\r$\nCeci est une version alpha. Le son et les réglages peuvent encore changer : gardez une copie des projets qui comptent pour vous."
LangString FinishText ${LANG_ENGLISH} "Nebula is installed. Open your DAW and rescan your plugins. Nebula is listed as an effect by ${PUBLISHER}.$\r$\n$\r$\nIts manual is in the Start menu, under Nebula manual, and behind the logo in the plugin."
LangString FinishText ${LANG_FRENCH} "Nebula est installé. Ouvrez votre DAW et relancez la recherche de plugins. Nebula y figure parmi les effets, sous ${PUBLISHER}.$\r$\n$\r$\nSon manuel est dans le menu Démarrer, sous Nebula manual, et derrière le logo du plugin."
LangString NeedsWindows10 ${LANG_ENGLISH} "Nebula needs 64-bit Windows 10 or later."
LangString NeedsWindows10 ${LANG_FRENCH} "Nebula demande Windows 10 64 bits ou plus récent."
LangString InUse ${LANG_ENGLISH} "Nebula is in use. Close your DAW, then try again."
LangString InUse ${LANG_FRENCH} "Nebula est en cours d'utilisation. Fermez votre DAW, puis réessayez."
LangString NotOurs ${LANG_ENGLISH} "Another plugin already uses this name:$\r$\n$COMMONFILES64\VST3\Nebula.vst3$\r$\n$\r$\nNothing was changed. Move that file elsewhere to install Nebula."
LangString NotOurs ${LANG_FRENCH} "Un autre plugin utilise déjà ce nom :$\r$\n$COMMONFILES64\VST3\Nebula.vst3$\r$\n$\r$\nRien n'a été modifié. Déplacez ce fichier pour installer Nebula."

!macro CheckNotInUse
  ; A DAW that has the plugin loaded keeps the file locked. Opening it for writing shows that before anything changes.
  retry:
  ${If} ${FileExists} "$COMMONFILES64\VST3\Nebula.vst3\${BINARY}"
    ClearErrors
    FileOpen $0 "$COMMONFILES64\VST3\Nebula.vst3\${BINARY}" a
    ${If} ${Errors}
      MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "$(InUse)" /SD IDCANCEL IDRETRY retry
      SetErrorLevel 2
      Abort
    ${EndIf}
    FileClose $0
  ${EndIf}
!macroend

!macro RemoveRecordings
  Delete "${RESOURCES}\aside.bin"
  Delete "${RESOURCES}\LICENCE-MUSIC.txt"
  RMDir "${RESOURCES}"
!macroend

Var Step      ; "check", "open" or "remove"
Var Foreign   ; "yes" once another maker's plugin is found

; Takes a path. Gives "ours", "foreign", or "unknown" when the file names no maker.
; Every Nebula we have built names ORBITAL SYSTEM in its version information, test builds included.
Function MakerOf
  Exch $0
  Push $1
  Push $2
  Push $3
  Push $4
  Push $5
  StrCpy $5 "unknown"
  System::Call 'version::GetFileVersionInfoSizeW(w r0, p 0) i.r1'
  ${If} $1 > 0
    System::Alloc $1
    Pop $2
    System::Call 'version::GetFileVersionInfoW(w r0, i 0, i r1, p r2) i.r3'
    ${If} $3 <> 0
      StrCpy $5 "foreign"
      System::Call 'version::VerQueryValueW(p r2, w "\StringFileInfo\040904E4\CompanyName", *p .r3, *i .r4) i.r1'
      ${If} $1 <> 0
        System::Call '*$3(&w${NSIS_MAX_STRLEN} .r4)'
        ${If} $4 == "${PUBLISHER}"
          StrCpy $5 "ours"
        ${EndIf}
      ${EndIf}
    ${EndIf}
    System::Free $2
  ${EndIf}
  StrCpy $0 $5
  Pop $5
  Pop $4
  Pop $3
  Pop $2
  Pop $1
  Exch $0
FunctionEnd

; Takes the path of one plugin file. Checks whose it is and that no DAW holds it, or removes it.
Function EarlierFile
  Exch $0
  Push $1
  Push $2
  ${If} $Step == "check"
    Push $0
    Call MakerOf
    Pop $1
    ; An install of ours that was cut short leaves a file that names nobody.
    ${If} $1 == "unknown"
    ${AndIf} $0 == "$COMMONFILES64\VST3\Nebula.vst3\${BINARY}"
      ReadRegStr $2 HKLM "${UNINSTALL_KEY}" "Publisher"
      ${If} $2 == "${PUBLISHER}"
        StrCpy $1 "ours"
      ${EndIf}
    ${EndIf}
    ${If} $1 != "ours"
      StrCpy $Foreign "yes"
    ${EndIf}
  ${Else}
    SetFileAttributes $0 NORMAL
    retry:
    ClearErrors
    ${If} $Step == "open"
      FileOpen $1 $0 a
      ${IfNot} ${Errors}
        FileClose $1
      ${EndIf}
    ${Else}
      Delete $0
    ${EndIf}
    ${If} ${Errors}
      MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "$(InUse)" /SD IDCANCEL IDRETRY retry
      SetErrorLevel 2
      Abort
    ${EndIf}
  ${EndIf}
  Pop $2
  Pop $1
  Pop $0
FunctionEnd

; Takes a path, a plugin file or a folder, and gives every plugin file in it to EarlierFile.
Function EarlierPath
  Exch $0
  Push $1
  Push $2
  ${If} ${FileExists} "$0\*.*"
    FindFirst $1 $2 "$0\*.*"
    ${DoWhile} $2 != ""
      ${If} $2 != "."
      ${AndIf} $2 != ".."
        ${If} ${FileExists} "$0\$2\*.*"
          Push "$0\$2"
          Call EarlierPath
        ${Else}
          StrCpy $2 "$0\$2"
          Push $2
          StrCpy $2 $2 "" -5
          ${If} $2 == ".vst3"
            Call EarlierFile
          ${Else}
            Pop $2
          ${EndIf}
        ${EndIf}
      ${EndIf}
      FindNext $1 $2
    ${Loop}
    FindClose $1
    ${If} $Step == "remove"
      RMDir $0   ; only when empty
    ${EndIf}
  ${ElseIf} ${FileExists} $0
    Push $0
    Call EarlierFile
  ${EndIf}
  Pop $2
  Pop $1
  Pop $0
FunctionEnd

Function .onInit
  ${IfNot} ${AtLeastWin10}
    MessageBox MB_OK|MB_ICONSTOP "$(NeedsWindows10)" /SD IDOK
    SetErrorLevel 2
    Abort
  ${EndIf}
FunctionEnd

Section "Nebula"
  SetShellVarContext all
  SetRegView 64

  ; An earlier Nebula of ours can be a folder, a single file copied by hand, or a copy inside a copy: all are replaced.
  ; Another maker's plugin is left alone, and nothing changes before every file has been checked.
  StrCpy $Foreign "no"
  StrCpy $Step "check"
  Push "$COMMONFILES64\VST3\Nebula.vst3"
  Call EarlierPath
  ${If} $Foreign == "yes"
    MessageBox MB_OK|MB_ICONSTOP "$(NotOurs)" /SD IDOK
    SetErrorLevel 2
    Abort
  ${EndIf}
  ; A DAW that has the plugin loaded keeps the file locked. Opening it for writing shows that before anything changes.
  StrCpy $Step "open"
  Push "$COMMONFILES64\VST3\Nebula.vst3"
  Call EarlierPath
  StrCpy $Step "remove"
  Push "$COMMONFILES64\VST3\Nebula.vst3"
  Call EarlierPath

  SetOverwrite on
  SetOutPath "$COMMONFILES64\VST3\Nebula.vst3\Contents\x86_64-win"
  File "${PLUGIN}/Contents/x86_64-win/Nebula.vst3"
  !insertmacro RemoveRecordings   ; of an older version
!ifdef RECORDINGS
  SetOutPath "${RESOURCES}"
  File "${PLUGIN}/Contents/Resources/aside.bin"
  File "${PLUGIN}/Contents/Resources/LICENCE-MUSIC.txt"
!endif

  SetOutPath "$INSTDIR"
  File "${LICENCES}/LICENSE.txt"
  File "${LICENCES}/THIRD-PARTY-NOTICES.txt"
  RMDir /r "$INSTDIR\Manual"   ; an older one
  SetOutPath "$INSTDIR\Manual"
  File /r "${MANUAL}/*"
  SetOutPath "$INSTDIR"
  CreateShortcut "$SMPROGRAMS\Nebula manual.lnk" "$INSTDIR\Manual\index.html"
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayName" "Nebula"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "Publisher" "${PUBLISHER}"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayIcon" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKLM "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKLM "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKLM "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINSTALL_KEY}" "NoRepair" 1
  ${GetSize} "$COMMONFILES64\VST3\Nebula.vst3" "/S=0K" $0 $1 $2
  WriteRegDWORD HKLM "${UNINSTALL_KEY}" "EstimatedSize" $0
SectionEnd

; Removes only what the installer wrote. Presets in Documents stay.
Section "Uninstall"
  SetShellVarContext all
  SetRegView 64
  !insertmacro CheckNotInUse
  Delete "$COMMONFILES64\VST3\Nebula.vst3\${BINARY}"
  RMDir "$COMMONFILES64\VST3\Nebula.vst3\Contents\x86_64-win"
  !insertmacro RemoveRecordings
  RMDir "$COMMONFILES64\VST3\Nebula.vst3\Contents"
  RMDir "$COMMONFILES64\VST3\Nebula.vst3"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\THIRD-PARTY-NOTICES.txt"
  RMDir /r "$INSTDIR\Manual"
  Delete "$SMPROGRAMS\Nebula manual.lnk"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  RMDir "$PROGRAMFILES64\${PUBLISHER}"
  DeleteRegKey HKLM "${UNINSTALL_KEY}"
SectionEnd
