# MIT License - see LICENSE
#
# ghcr.io/open-nt/nt6: Ubuntu or AlmaLinux with Nt 6 and a C++ toolchain installed from
# packages.open-nt.org, for CI jobs that build against Nt (container: ghcr.io/open-nt/nt6:latest).
# Built and pushed by .github/workflows/container.yml after each final release.
#
#   docker build --build-arg BASE=ubuntu:24.04 --build-arg NT_VERSION=6.2.1 packaging/container
#   docker build --build-arg BASE=almalinux:9 --build-arg NT_VERSION=6.2.1 packaging/container
ARG BASE=ubuntu:24.04
FROM ${BASE}

ARG NT_VERSION=latest

COPY install-nt6.sh /usr/local/sbin/install-nt6
RUN NT_VERSION="$NT_VERSION" NT_IMAGE=1 /usr/local/sbin/install-nt6

LABEL org.opencontainers.image.source="https://github.com/open-nt/Nt6" \
      org.opencontainers.image.description="Nt 6 (development files and tools) with CMake, a C++ compiler, Ninja and Xvfb" \
      org.opencontainers.image.licenses="MIT"
