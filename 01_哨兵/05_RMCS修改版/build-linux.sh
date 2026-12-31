#!/bin/bash
set -eo pipefail
cd "$(dirname "$0")"
image=qzhhhi/rmcs-develop@sha256:b63c90cb547234ed323d9bae016b4b64208c6f91361bf4782eea8d121f72b9af
dest=/opt/rmcs-local
docker info >/dev/null 2>&1 || service docker start
docker image inspect "$image" >/dev/null 2>&1 || docker pull "$image"
install -d -o 1000 -g 1000 "$dest" "$dest/rmcs_ws" "$dest/rmcs_ws/src"
rsync -rlt --exclude=.git --exclude=.ssh --exclude=.env RMCS/rmcs_ws/src/ "$dest/rmcs_ws/src/"
sed 's/\r$//' RMCS/.script/build-rmcs > "$dest/build-rmcs"
cp guard_test.cpp remote_integration.cpp test_linux.py "$dest/"
docker image inspect -f '{{index .RepoDigests 0}}' "$image" | tee image-id.txt
docker run --rm --user 1000:1000 --cap-drop ALL --security-opt=no-new-privileges \
  --mount "type=bind,src=$dest,dst=/workspaces/RMCS" \
  -w /workspaces/RMCS -e RMCS_PATH=/workspaces/RMCS -e CMAKE_BUILD_PARALLEL_LEVEL=2 \
  -e RMCS_USE_LLVM=ON -e MAKEFLAGS=-j2 --entrypoint bash "$image" -c '
    set -eo pipefail
    source /opt/ros/jazzy/setup.bash
    clang++ --version | head -1
    clang++ -std=c++23 -I rmcs_ws/src/rmcs_core/src guard_test.cpp -o guard_test
    ./guard_test
    bash build-rmcs --executor sequential --packages-up-to "$@"
    python3 test_linux.py
  ' bash "$@" 2>&1 | tee rmcs-build.log
