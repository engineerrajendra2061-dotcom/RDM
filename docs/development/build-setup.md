# Development Build Setup

## Prerequisites (Debian / Ubuntu / Zorin OS)

Install the native C++20, Qt 6, libcurl, OpenSSL, SQLite, and testing toolchain:

```bash
sudo apt-get update
sudo apt-get install -y \
  build-essential \
  cmake \
  ninja-build \
  git \
  pkg-config \
  clang-tidy \
  qt6-base-dev \
  qt6-svg-dev \
  libcurl4-openssl-dev \
  libsqlite3-dev \
  libssl-dev \
  libgtest-dev
```

Optional packaging tools:
- `dpkg-dev` (for `dpkg-shlibdeps` when building `RDM-amd64.deb`)
- `nsis` (for validating NSIS installer scripts)

## Configure, Build, and Test

### Debug + Sanitizers (ASan + UBSan)

```bash
cmake --preset linux-debug-asan
cmake --build --preset linux-debug-asan
ctest --preset linux-debug-asan --output-on-failure
```

### Release Build

```bash
cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release --output-on-failure
```

### Windows (MSVC + Qt 6 + vcpkg/SDK)

```powershell
cmake --preset windows-release
cmake --build --preset windows-release
ctest --preset windows-release --output-on-failure
```
