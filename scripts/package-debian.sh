#!/usr/bin/env bash
set -euo pipefail

VERSION="${1:-0.1.0}"
PRESET="${2:-linux-release}"
OUT_DEB_ARG="${3:-}"
SKIP_TESTS="${SKIP_TESTS:-0}"

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${REPO_ROOT}/build/${PRESET}"
STAGE_DIR="${REPO_ROOT}/build/deb-staging"
DIST_DIR="${REPO_ROOT}/dist"

if [[ -z "${OUT_DEB_ARG}" ]]; then
    OUT_DEB="${DIST_DIR}/RDM-amd64.deb"
elif [[ "${OUT_DEB_ARG}" = /* ]]; then
    OUT_DEB="${OUT_DEB_ARG}"
else
    OUT_DEB="${REPO_ROOT}/${OUT_DEB_ARG}"
fi

cd "${REPO_ROOT}"

echo "==> Configuring CMake preset: ${PRESET}"
cmake --preset "${PRESET}"

echo "==> Building RDM ${VERSION}"
cmake --build --preset "${PRESET}" --parallel

if [[ "${SKIP_TESTS}" != "1" ]]; then
    echo "==> Running CTest suite"
    QT_QPA_PLATFORM=offscreen ctest --preset "${PRESET}" --output-on-failure
fi

echo "==> Staging all-in-one Debian/Ubuntu/Zorin OS package in ${STAGE_DIR}"
rm -rf "${STAGE_DIR}"
mkdir -p "${STAGE_DIR}/DEBIAN" "$(dirname "${OUT_DEB}")"

DESTDIR="${STAGE_DIR}" cmake --install "${BUILD_DIR}" --prefix /usr

for bin in rdm rdm-native-host; do
    if [[ ! -x "${STAGE_DIR}/usr/bin/${bin}" ]]; then
        echo "ERROR: Expected executable missing from staging: /usr/bin/${bin}" >&2
        exit 1
    fi
done

# Bundle packaged Firefox XPI inside /usr/share/rdm/extensions AND system-wide Mozilla extensions dir
if command -v zip >/dev/null 2>&1 && [[ -d "${REPO_ROOT}/extensions/firefox" ]]; then
    mkdir -p \
        "${STAGE_DIR}/usr/share/rdm/extensions" \
        "${STAGE_DIR}/usr/share/mozilla/extensions/{ec8030f7-c20a-464f-9b0e-13a3a9e97384}"
    (cd "${REPO_ROOT}/extensions/firefox" && zip -q -r "${STAGE_DIR}/usr/share/rdm/extensions/rdm-firefox.xpi" .)
    cp "${STAGE_DIR}/usr/share/rdm/extensions/rdm-firefox.xpi" \
       "${STAGE_DIR}/usr/share/mozilla/extensions/{ec8030f7-c20a-464f-9b0e-13a3a9e97384}/rdm@rdm-project.org.xpi"
fi

# Install system-wide Native Messaging host manifests for Chrome, Chromium, Brave, Edge, and Firefox
mkdir -p \
    "${STAGE_DIR}/etc/opt/chrome/native-messaging-hosts" \
    "${STAGE_DIR}/etc/chromium/native-messaging-hosts" \
    "${STAGE_DIR}/etc/brave/native-messaging-hosts" \
    "${STAGE_DIR}/etc/opt/edge/native-messaging-hosts" \
    "${STAGE_DIR}/usr/lib/mozilla/native-messaging-hosts"

cat > "${STAGE_DIR}/etc/opt/chrome/native-messaging-hosts/org.rdm.native_host.json" <<'EOF'
{
  "name": "org.rdm.native_host",
  "description": "RDM Rapid Download Manager Native Messaging Host",
  "path": "/usr/bin/rdm-native-host",
  "type": "stdio",
  "allowed_origins": [
    "chrome-extension://rdmcompanionextensionid00000000/"
  ]
}
EOF
cp "${STAGE_DIR}/etc/opt/chrome/native-messaging-hosts/org.rdm.native_host.json" \
   "${STAGE_DIR}/etc/chromium/native-messaging-hosts/org.rdm.native_host.json"
cp "${STAGE_DIR}/etc/opt/chrome/native-messaging-hosts/org.rdm.native_host.json" \
   "${STAGE_DIR}/etc/brave/native-messaging-hosts/org.rdm.native_host.json"
cp "${STAGE_DIR}/etc/opt/chrome/native-messaging-hosts/org.rdm.native_host.json" \
   "${STAGE_DIR}/etc/opt/edge/native-messaging-hosts/org.rdm.native_host.json"

cat > "${STAGE_DIR}/usr/lib/mozilla/native-messaging-hosts/org.rdm.native_host.json" <<'EOF'
{
  "name": "org.rdm.native_host",
  "description": "RDM Rapid Download Manager Native Messaging Host",
  "path": "/usr/bin/rdm-native-host",
  "type": "stdio",
  "allowed_extensions": [
    "rdm@rdm-project.org"
  ]
}
EOF

# Render DEBIAN/control and maintainer scripts
sed "s/@VERSION@/${VERSION}/g" "${REPO_ROOT}/packaging/debian/control.in" > "${STAGE_DIR}/DEBIAN/control"
cp "${REPO_ROOT}/packaging/debian/postinst" "${STAGE_DIR}/DEBIAN/postinst"
cp "${REPO_ROOT}/packaging/debian/postrm" "${STAGE_DIR}/DEBIAN/postrm"
chmod 0755 "${STAGE_DIR}/DEBIAN/postinst" "${STAGE_DIR}/DEBIAN/postrm"

# Compute Installed-Size in KiB
INSTALLED_SIZE="$(du -sk "${STAGE_DIR}/usr" "${STAGE_DIR}/etc" 2>/dev/null | awk '{sum += $1} END {print sum}')"
echo "Installed-Size: ${INSTALLED_SIZE}" >> "${STAGE_DIR}/DEBIAN/control"

echo "==> Building ${OUT_DEB}"
dpkg-deb --root-owner-group --build "${STAGE_DIR}" "${OUT_DEB}"

echo "==> Verifying package metadata and contents"
dpkg-deb --info "${OUT_DEB}"
dpkg-deb --contents "${OUT_DEB}"

echo "==> Packaged successfully: ${OUT_DEB}"
