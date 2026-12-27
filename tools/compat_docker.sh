#!/bin/sh
# コンテナの中で tools/compat/run.py を動かす。tuitkinterとライブラリは、コンテナの中でPyPIから入れるので、
# この機械には何も入らない。画面とログは compat-out/ (か $COMPAT_OUT) に残る。
#
#   tools/compat_docker.sh                              # Debian bookworm(Tcl/Tk 8.6)
#   tools/compat_docker.sh tksheet_demo                 # 一部のケースだけ
#   COMPAT_IMAGE=fedora:latest tools/compat_docker.sh   # ほかのディストリビューション(aptでなくdnf)
#   tools/compat_docker.sh --platform linux/arm/v7      # qemu-user-staticで
#   DOCKER=podman tools/compat_docker.sh
#   TUITK_OPTS=x11 tools/compat_docker.sh customtkinter_demo   # tuitkの指定はコンテナに渡す
#   make sdist && COMPAT_TUITKINTER=dist/tuitkinter-0.4.0.tar.gz tools/compat_docker.sh
#                                                       # PyPIでなく、手元で作ったsdistを入れる(コンテナの中でビルドする)
set -e
DOCKER=${DOCKER:-docker}
IMAGE=${COMPAT_IMAGE:-debian:bookworm}
OUT=${COMPAT_OUT:-compat-out}
# 指定がなければこの機械のアーキテクチャ。指定しないと、手元にある別のアーキテクチャのイメージがそのまま使われる
case $(uname -m) in
    x86_64) PLATFORM=linux/amd64 ;;
    aarch64 | arm64) PLATFORM=linux/arm64 ;;
    armv7l) PLATFORM=linux/arm/v7 ;;
    *) PLATFORM= ;;
esac
if [ "$1" = "--platform" ]; then
    PLATFORM=$2
    shift 2
fi
LIBRARIES="customtkinter tksheet ttkbootstrap pillow matplotlib"
cd "$(dirname "$0")/.."
case $OUT in /*) ;; *) OUT=$PWD/$OUT ;; esac
mkdir -p "$OUT"
if [ -n "$COMPAT_TUITKINTER" ]; then
    SDIST=$(cd "$(dirname "$COMPAT_TUITKINTER")" && pwd)/$(basename "$COMPAT_TUITKINTER")
    MOUNT="-v $SDIST:/pkg/$(basename "$SDIST"):ro"
    PACKAGES="/pkg/$(basename "$SDIST") $LIBRARIES"
    APT_BUILD="build-essential pkg-config tcl-dev"
    DNF_BUILD="gcc make pkgconf-pkg-config tcl-devel"
else
    PACKAGES="tuitkinter $LIBRARIES"
fi
# shellcheck disable=SC2086
exec "$DOCKER" run --rm ${PLATFORM:+--platform $PLATFORM} $MOUNT ${TUITK_OPTS:+-e TUITK_OPTS=$TUITK_OPTS} \
    -v "$PWD/tools/compat:/compat:ro" -v "$OUT:/out" "$IMAGE" sh -c "
    set -e
    if command -v apt-get >/dev/null; then
        apt-get update -qq
        DEBIAN_FRONTEND=noninteractive apt-get install -y -qq python3-tk python3-pip idle $APT_BUILD >/dev/null
    else
        dnf install -y -q python3-tkinter python3-pip python3-idle $DNF_BUILD >/dev/null
    fi
    pip install -q --break-system-packages $PACKAGES 2>/dev/null || pip install -q $PACKAGES
    status=0
    python3 /compat/run.py --out /out --json /out/results.json $* || status=\$?
    chown -R $(id -u):$(id -g) /out
    exit \$status
"
