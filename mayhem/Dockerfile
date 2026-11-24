# syntax=docker/dockerfile:1.7
#
# Commit image for rev.ng (savantenvs/revng). Built on the org base; see mayhem/build.sh.
FROM ghcr.io/savantenvs/base:20261023

ARG COMMIT
ARG REPO_URL
ARG SOURCE_DATE_EPOCH
ARG SANITIZER_FLAGS
ARG COVERAGE_FLAGS=
ARG MAYHEM_JOBS=

# Build tools and the libraries revng's CMake needs from the system. The tuple-tree code generator
# (scripts/tuple-tree-generate.py) needs PyYAML, Jinja2, jsonschema and black.
USER root
RUN [ -n "$SOURCE_DATE_EPOCH" ] && repro-sources-list.sh || true ; \
    apt-get update && apt-get install -yq --no-install-recommends \
        ca-certificates curl xz-utils git cmake ninja-build \
        python3 python3-dev python3-yaml python3-jinja2 python3-jsonschema black \
        libarchive-dev libzstd-dev zlib1g-dev libsqlite3-dev \
 && rm -rf /var/lib/apt/lists/*

# revng only builds against rev.ng's fork of LLVM 16 (+ MLIR + Clang) and the libc++ 16 that fork is
# built with (revng explicitly instantiates libc++-16 internals, so Debian's libc++ 19 cannot be used).
# Building that LLVM from source takes hours, so we take rev.ng's own prebuilt orchestra archives
# from its public binary-archives repository (git LFS), pinned by their sha256 object id:
#   llvm (lib64/llvm/llvm: LLVM/MLIR/Clang 16 shared libs + CMake configs, revng/llvm-project 42e31c52)
#   clang-runtime (libc++/libc++abi 16 headers + libs), jemalloc (an LLVM runtime dependency),
#   boost 1.81 (built against libc++; Boost.Test for the upstream unit tests used by test.sh).
# LLVM ships only as shared libraries in these archives, so this dep holds .so files.
ARG ORC=/opt/toolchains/deps/revng-orchestra-llvm16
ARG LFS=https://rev.ng/gitlab/revng/binary-archives.git/gitlab-lfs/objects
RUN set -eux; mkdir -p "$ORC" /tmp/orc; cd /tmp/orc; \
    for o in \
      47ca172f7ce108ec5b4f03381d47a6340064712cb240a64fcec36ee2379dade9 \
      e774c3588dd10b59372584a9c6276fdc019be0adabd11d73cf4c1192e70c5535 \
      ef95b4094e13f1ec67269a7d3cc0c7db5b4a0fda4fe2be5b1d480ccdfd3f107e \
      849c279ee600a2356dff85ccb56bb945b637873ac2177fcf9919ddcd5f956b51 ; do \
        curl -fsSL --retry 5 -o a.tar.xz "$LFS/$o"; \
        echo "$o  a.tar.xz" | sha256sum -c -; \
        tar -xJf a.tar.xz -C "$ORC" --no-same-owner; rm -f a.tar.xz; \
    done; \
    cd /; rm -rf /tmp/orc; chmod -R a+rX "$ORC"

USER mayhem
WORKDIR /mayhem
COPY --chown=2000:2000 . /mayhem

RUN if [ -x /opt/mayhem/ccache/prefill ]; then /opt/mayhem/ccache/prefill bash mayhem/build.sh; \
    else bash mayhem/build.sh; fi

RUN if [ -f mayhem/test.sh ]; then bash mayhem/test.sh; else echo "no mayhem/test.sh — repo ships no functional tests"; fi

LABEL org.opencontainers.image.source="${REPO_URL}" \
      org.opencontainers.image.revision="${COMMIT}" \
      rlenv.tier="commit" \
      rlenv.source_date_epoch="${SOURCE_DATE_EPOCH}" \
      rlenv.user="mayhem"

USER mayhem
WORKDIR /mayhem
