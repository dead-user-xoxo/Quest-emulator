#!/bin/zsh
# Configures the macOS build. Source = this repo; build folder + dependency sources live in "Others/Build work".
R="${QE_PROJECT:-${0:A:h:h:h:h}}"  # the folder that holds "Source code" and "Others"
S="$R/Source code"
B="$R/Others/Build work"
OUT="${QE_OUT:-$B/mac-build}"  # set QE_OUT to build somewhere else
MIN="${QE_MIN_MACOS:-}"        # set QE_MIN_MACOS=13.0 to build for older macOS (empty = this Mac's version)
JH=/opt/homebrew/opt/openjdk@21/libexec/openjdk.jdk/Contents/Home
args=()
for d in "$B/_deps"/*-src(N); do
  n=$(basename "$d" -src); N=${(U)n}
  args+=("-DFETCHCONTENT_SOURCE_DIR_${N}=$d")
done
cmake -S "$S" -B "$OUT" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  ${MIN:+-DCMAKE_OSX_DEPLOYMENT_TARGET=$MIN} ${MIN:+-DHAVE_PIPE2=0} -DQUESTEMULATOR_BUILD_LAUNCHER=ON -DQUESTEMULATOR_BUILD_TESTS=OFF \
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON "${args[@]}" \
  -DQUESTEMULATOR_JAVA_HOME="$JH" -DQUESTEMULATOR_HOST_JAVA_HOME="$JH" \
  -DQUESTEMULATOR_ANGLE_ROOT="$S/.deps/angle/d2e5e488da0c6215f8276e5b8d992a4a6ec20c32" \
  -DQUESTEMULATOR_FETCH_CACHE_DIR="$B/fetch-cache" \
  -DQUESTEMULATOR_FFMPEG_ROOT="${QE_FFMPEG_ROOT:-$S/.deps/ffmpeg-mac/install}" \
  -DQUESTEMULATOR_PROBE_CACHE=OFF
echo "CONFIGURE-EXIT $?"
