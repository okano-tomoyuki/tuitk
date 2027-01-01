#!/bin/sh
# コンテナの中で tools/bench.py を動かす。GUIは仮のXサーバー(Xvfb)に描き、そのCPUとメモリも測る。
# tuitkinterはPyPIのwheelを入れる(利用者が入れるものと同じ)。
#
#   tools/bench_docker.sh                                # この機械のアーキテクチャ
#   tools/bench_docker.sh --platform linux/arm/v7        # armv7l(qemuでは時間は当てにならない。メモリは参考になる)
#   DOCKER=podman tools/bench_docker.sh --repeat 5       # podman(Armadilloなど)。残りはbench.pyへ
#
# 終わりに、Xvfbと、それが要るライブラリが、ディスクをどれだけ使うかも出す。
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
DOCKER=${DOCKER:-docker}
IMAGE=${BENCH_IMAGE:-debian:bookworm}
# 指定がなければこの機械のアーキテクチャ。指定しないと、手元にある別のアーキテクチャのイメージがそのまま使われる
case $(uname -m) in
    x86_64) PLATFORM=linux/amd64 ;;
    aarch64 | arm64) PLATFORM=linux/arm64 ;;
    armv7l) PLATFORM=linux/arm/v7 ;;
    *) PLATFORM= ;;
esac
if [ "${1:-}" = "--platform" ]; then
    PLATFORM=$2
    shift 2
fi
# shellcheck disable=SC2086
exec $DOCKER run --rm ${PLATFORM:+--platform $PLATFORM} -e LANG=C.UTF-8 -e DEBIAN_FRONTEND=noninteractive -v "$ROOT/tools:/bench:ro" "$IMAGE" \
    sh -c '
set -e
apt-get update -qq
apt-get install -y -qq python3-tk python3-pip >/dev/null
pip install -q --break-system-packages --root-user-action=ignore tuitkinter
before=$(du -sxm /usr | cut -f1)
apt-get install -y -qq xvfb >/dev/null
after=$(du -sxm /usr | cut -f1)
Xvfb :99 -screen 0 1280x800x24 -nolisten tcp >/dev/null 2>&1 &
XPID=$!
sleep 1
DISPLAY=:99 BENCH_XSERVER_PID=$XPID TUITKINTER_PATH=/nonexistent python3 /bench/bench.py "$@"
echo
echo "Xvfb and the libraries it needs: $((after - before)) MiB on disk"
kill $XPID
' bench "$@"
