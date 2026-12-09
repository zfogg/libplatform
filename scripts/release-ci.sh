#!/usr/bin/env bash
set -euo pipefail
while (($#)); do
  case "$1" in
    --os) os=$2; shift 2 ;;
    --arch) arch=$2; shift 2 ;;
    --output) output=$2; shift 2 ;;
    *) echo "Unknown argument: $1" >&2; exit 2 ;;
  esac
done
: "${os:?}" "${arch:?}" "${output:?}"
mkdir -p "$output"
set -euxo pipefail
if [ "$os" = linux ] && [ "$arch" = arm64 ]; then
  docker run --rm --platform linux/arm64 \
    -v "$PWD:/src" -w /src arm64v8/ubuntu:24.04 bash -euxo pipefail -c '
      apt-get update
      DEBIAN_FRONTEND=noninteractive apt-get install -y cmake ninja-build gcc musl-tools zip
      for linkage in static shared; do
        shared=OFF; [ "$linkage" = shared ] && shared=ON
        cmake -S . -B "build-$linkage" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=$shared -DLIBPLATFORM_BUILD_TESTS=ON -DCMAKE_C_COMPILER=musl-gcc -DCMAKE_C_FLAGS=-mno-outline-atomics
        cmake --build "build-$linkage"
        ctest --test-dir "build-$linkage" --output-on-failure
        cmake --install "build-$linkage" --prefix "stage-$linkage"
      done
      mkdir -p package/static package/shared
      cp RELEASE.md package/README.md
      cp -R stage-static/* package/static/
      cp -R stage-shared/* package/shared/
      zip -r "libplatform-linux-arm64.zip" package
    '
  mv "libplatform-linux-arm64.zip" "$output/"
  exit 0
fi
for linkage in static shared; do
  shared=OFF; [ "$linkage" = shared ] && shared=ON
  compiler=""
  if [ "$os" = linux ] && [ "$linkage" = static ] && [ "$arch" = x86_64 ]; then compiler='-DCMAKE_C_COMPILER=musl-gcc'; fi
  if [ "$os" = windows ] && [ "$arch" = arm64 ]; then
    cmake -S . -B "build-$linkage" -G "Visual Studio 18 2026" -A ARM64 -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=$shared -DLIBPLATFORM_BUILD_TESTS=OFF
    cmake --build "build-$linkage" --config Release
    # The hosted x64 runner cannot execute the ARM64 test binary.
    cmake --install "build-$linkage" --config Release --prefix "stage-$linkage"
  else
    cmake -S . -B "build-$linkage" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=$shared -DLIBPLATFORM_BUILD_TESTS=ON $compiler
    cmake --build "build-$linkage"
    ctest --test-dir "build-$linkage" --output-on-failure
    cmake --install "build-$linkage" --prefix "stage-$linkage"
  fi
done
mkdir -p package/static package/shared
cp RELEASE.md package/README.md
cp -R stage-static/* package/static/
cp -R stage-shared/* package/shared/
if [ "$os" = windows ]; then
  7z a "libplatform-$os-$arch.zip" package
else
  zip -r "libplatform-$os-$arch.zip" package
fi

mv "libplatform-$os-$arch.zip" "$output/"
