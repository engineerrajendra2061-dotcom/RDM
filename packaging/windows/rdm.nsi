!include "MUI2.nsh"
!include "FileFunc.nsh"
!include "WordFunc.nsh"

!define PRODUCT_NAME "RDM — Rapid Download Manager"
!define PRODUCT_SHORT_NAME "RDM"
!ifndef PRODUCT_VERSION
  !define PRODUCT_VERSION "0.1.0"
!endif
!define PRODUCT_PUBLISHER "RDM Project"
!define PRODUCT_WEB_SITE "https://github.com/rdm-project/rdm"
!define PRODUCT_UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${PRODUCT_SHORT_NAME}"
!define NATIVE_HOST_NAME "org.rdm.native_host"

Name "${PRODUCT_NAME} ${PRODUCT_VERSION}"
OutFile "..\..\dist\RDM-Setup.exe"
InstallDir "$PROGRAMFILES64\RDM"
InstallDirRegKey HKLM "Software\${PRODUCT_SHORT_NAME}" "InstallDir"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
Unicode True

!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "..\..\LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\rdm.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Launch RDM — Rapid Download Manager"
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Section "RDM Core Application (Required)" SecCore
  SectionIn RO
  SetOutPath "$INSTDIR"

  ; Stage files produced by scripts/package-windows.ps1
  File /r "..\..\build\stage-windows\*.*"

  WriteRegStr HKLM "Software\${PRODUCT_SHORT_NAME}" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "Software\${PRODUCT_SHORT_NAME}" "Version" "${PRODUCT_VERSION}"

  WriteUninstaller "$INSTDIR\Uninstall-RDM.exe"

  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  IntFmt $0 "0x%08X" $0

  WriteRegStr HKLM "${PRODUCT_UNINST_KEY}" "DisplayName" "${PRODUCT_NAME}"
  WriteRegStr HKLM "${PRODUCT_UNINST_KEY}" "DisplayVersion" "${PRODUCT_VERSION}"
  WriteRegStr HKLM "${PRODUCT_UNINST_KEY}" "Publisher" "${PRODUCT_PUBLISHER}"
  WriteRegStr HKLM "${PRODUCT_UNINST_KEY}" "URLInfoAbout" "${PRODUCT_WEB_SITE}"
  WriteRegStr HKLM "${PRODUCT_UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${PRODUCT_UNINST_KEY}" "UninstallString" '"$INSTDIR\Uninstall-RDM.exe"'
  WriteRegDWORD HKLM "${PRODUCT_UNINST_KEY}" "EstimatedSize" "$0"
  WriteRegDWORD HKLM "${PRODUCT_UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${PRODUCT_UNINST_KEY}" "NoRepair" 1

  CreateDirectory "$SMPROGRAMS\${PRODUCT_NAME}"
  CreateShortCut "$SMPROGRAMS\${PRODUCT_NAME}\${PRODUCT_NAME}.lnk" "$INSTDIR\rdm.exe"
  CreateShortCut "$SMPROGRAMS\${PRODUCT_NAME}\Uninstall RDM.lnk" "$INSTDIR\Uninstall-RDM.exe"
SectionEnd

Section "Desktop Shortcut" SecDesktop
  CreateShortCut "$DESKTOP\${PRODUCT_NAME}.lnk" "$INSTDIR\rdm.exe"
SectionEnd

Section "Browser Extensions & Native Messaging Integration" SecBrowser
  ; Write manifests dynamically using the user's chosen $INSTDIR (escaped for JSON)
  CreateDirectory "$INSTDIR\manifests"
  ${WordReplace} "$INSTDIR\rdm-native-host.exe" "\" "\\" "+" $R0

  FileOpen $R1 "$INSTDIR\manifests\chrome_${NATIVE_HOST_NAME}.json" w
  FileWrite $R1 '{$\r$\n'
  FileWrite $R1 '  "name": "${NATIVE_HOST_NAME}",$\r$\n'
  FileWrite $R1 '  "description": "RDM Rapid Download Manager Native Messaging Host",$\r$\n'
  FileWrite $R1 '  "path": "$R0",$\r$\n'
  FileWrite $R1 '  "type": "stdio",$\r$\n'
  FileWrite $R1 '  "allowed_origins": [$\r$\n'
  FileWrite $R1 '    "chrome-extension://rdmcompanionextensionid00000000/"$\r$\n'
  FileWrite $R1 '  ]$\r$\n'
  FileWrite $R1 '}$\r$\n'
  FileClose $R1

  CopyFiles /SILENT "$INSTDIR\manifests\chrome_${NATIVE_HOST_NAME}.json" "$INSTDIR\manifests\edge_${NATIVE_HOST_NAME}.json"
  CopyFiles /SILENT "$INSTDIR\manifests\chrome_${NATIVE_HOST_NAME}.json" "$INSTDIR\manifests\brave_${NATIVE_HOST_NAME}.json"

  FileOpen $R1 "$INSTDIR\manifests\firefox_${NATIVE_HOST_NAME}.json" w
  FileWrite $R1 '{$\r$\n'
  FileWrite $R1 '  "name": "${NATIVE_HOST_NAME}",$\r$\n'
  FileWrite $R1 '  "description": "RDM Rapid Download Manager Native Messaging Host",$\r$\n'
  FileWrite $R1 '  "path": "$R0",$\r$\n'
  FileWrite $R1 '  "type": "stdio",$\r$\n'
  FileWrite $R1 '  "allowed_extensions": [$\r$\n'
  FileWrite $R1 '    "rdm@rdm-project.org"$\r$\n'
  FileWrite $R1 '  ]$\r$\n'
  FileWrite $R1 '}$\r$\n'
  FileClose $R1

  ; Register native messaging manifests for Chrome, Edge, Brave, and Firefox
  WriteRegStr HKLM "Software\Google\Chrome\NativeMessagingHosts\${NATIVE_HOST_NAME}" "" "$INSTDIR\manifests\chrome_${NATIVE_HOST_NAME}.json"
  WriteRegStr HKLM "Software\Microsoft\Edge\NativeMessagingHosts\${NATIVE_HOST_NAME}" "" "$INSTDIR\manifests\edge_${NATIVE_HOST_NAME}.json"
  WriteRegStr HKLM "Software\BraveSoftware\Brave-Browser\NativeMessagingHosts\${NATIVE_HOST_NAME}" "" "$INSTDIR\manifests\brave_${NATIVE_HOST_NAME}.json"
  WriteRegStr HKLM "Software\Mozilla\NativeMessagingHosts\${NATIVE_HOST_NAME}" "" "$INSTDIR\manifests\firefox_${NATIVE_HOST_NAME}.json"
SectionEnd

Section "Start RDM Automatically with Windows" SecAutostart
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "RDM" '"$INSTDIR\rdm.exe" --minimized'
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecCore} "Installs the RDM native desktop application, download engine, bundled browser extensions, and Qt 6 runtime libraries."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "Creates a Desktop shortcut for RDM — Rapid Download Manager."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecBrowser} "Registers the native messaging host for Google Chrome, Microsoft Edge, Brave, and Mozilla Firefox extensions."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecAutostart} "Starts RDM minimized in the system tray when signing in to Windows."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "RDM"
  DeleteRegKey HKLM "Software\Google\Chrome\NativeMessagingHosts\${NATIVE_HOST_NAME}"
  DeleteRegKey HKLM "Software\Microsoft\Edge\NativeMessagingHosts\${NATIVE_HOST_NAME}"
  DeleteRegKey HKLM "Software\BraveSoftware\Brave-Browser\NativeMessagingHosts\${NATIVE_HOST_NAME}"
  DeleteRegKey HKLM "Software\Mozilla\NativeMessagingHosts\${NATIVE_HOST_NAME}"
  DeleteRegKey HKLM "${PRODUCT_UNINST_KEY}"
  DeleteRegKey HKLM "Software\${PRODUCT_SHORT_NAME}"

  Delete "$DESKTOP\${PRODUCT_NAME}.lnk"
  RMDir /r "$SMPROGRAMS\${PRODUCT_NAME}"
  RMDir /r "$INSTDIR"
SectionEnd
