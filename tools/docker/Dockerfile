# Reproducible VERTEX build environment.
#   docker build -t vertex-build -f tools/docker/Dockerfile third_party
# The official devkitPro image is pinned by digest; bump it deliberately.
# It ships devkitA64, deko3d, switch-mesa and all host tools VERTEX needs.
FROM devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282
ENV PATH=/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:/opt/devkitpro/portlibs/switch/bin:$PATH
RUN ln -sf /usr/bin/python3 /usr/local/bin/python && git config --system --add safe.directory '*'
# Current Atmosphere-libs need a newer libnx than the packaged release.
COPY libnx /tmp/libnx
RUN make -C /tmp/libnx/nx -j4 && make -C /tmp/libnx/nx install && rm -rf /tmp/libnx
