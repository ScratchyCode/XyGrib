;------------------------------------------------------------------------------
; XyGrib in one file for Windows: a double click opens the program, nothing is
; installed and no administrator is needed.
;
; The first time (and after an update) it unpacks itself in the folder of the
; user, with a progress bar; from then on it only starts the program. The
; settings and the forecasts downloaded are elsewhere and are never touched.
;
; makensis -DSTAGING=<dir with XyGrib.exe, DLLs, data> -DBUILD=<id> -DOUT=<exe>
;------------------------------------------------------------------------------
Unicode true
!ifndef BUILD
  !error "BUILD is needed: it tells one version from another"
!endif

!include "FileFunc.nsh"
!include "LogicLib.nsh"

Name "XyGrib"
OutFile "${OUT}"
Icon "${ICON}"
!ifndef QUICK
  SetCompressor /SOLID lzma
!endif
RequestExecutionLevel user
ManifestDPIAware true
AutoCloseWindow true
ShowInstDetails nevershow
Caption "XyGrib"
SubCaption 3 " "
BrandingText " "

Page instfiles

LoadLanguageFile "${NSISDIR}\Contrib\Language files\English.nlf"
LoadLanguageFile "${NSISDIR}\Contrib\Language files\Italian.nlf"
LangString CLOSE_IT ${LANG_ENGLISH} "XyGrib is open: close it and press Retry to update it."
LangString CLOSE_IT ${LANG_ITALIAN} "XyGrib è aperto: chiudilo e premi Riprova per aggiornarlo."
LangString NO_SPACE ${LANG_ENGLISH} "XyGrib could not be unpacked. Is there enough room on the disk?"
LangString NO_SPACE ${LANG_ITALIAN} "Non riesco a preparare XyGrib. C'è abbastanza spazio sul disco?"

Var parameters

Function start
  SetOutPath "$INSTDIR"
  Exec '"$INSTDIR\XyGrib.exe" $parameters'
FunctionEnd

Function .onInit
  ${GetParameters} $parameters
  ; Fixed, and not from the command line: this directory is deleted by an update.
  StrCpy $INSTDIR "$LOCALAPPDATA\XyGrib-portatile"
  ; build.txt is written last: a copy without it is not complete.
  ClearErrors
  FileOpen $0 "$INSTDIR\build.txt" r
  ${IfNot} ${Errors}
    FileRead $0 $1
    FileClose $0
    ${If} $1 == "${BUILD}"
    ${AndIf} ${FileExists} "$INSTDIR\XyGrib.exe"
      Call start
      Quit
    ${EndIf}
  ${EndIf}
FunctionEnd

Section
  again:
  ClearErrors
  Delete "$INSTDIR\XyGrib.exe"
  ${If} ${Errors}
    MessageBox MB_RETRYCANCEL|MB_ICONINFORMATION "$(CLOSE_IT)" IDRETRY again
    Quit
  ${EndIf}
  Delete "$INSTDIR\build.txt"
  RMDir /r "$INSTDIR"
  SetOutPath "$INSTDIR"
  ClearErrors
  !ifdef NSIS_WIN32_MAKENSIS
    File /r "${STAGING}\*"
  !else
    File /r "${STAGING}/*"
  !endif
  FileOpen $0 "$INSTDIR\build.txt" w
  FileWrite $0 "${BUILD}"
  FileClose $0
  ${If} ${Errors}
    Delete "$INSTDIR\build.txt"
    MessageBox MB_OK|MB_ICONSTOP "$(NO_SPACE)"
    Quit
  ${EndIf}
  Call start
SectionEnd
