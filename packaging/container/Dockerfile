# MIT License - see LICENSE
#
# ghcr.io/open-nt/nt6: Ubuntu with Nt 6 and a C++ toolchain installed from packages.open-nt.org,
# for CI jobs that build against Nt (container: ghcr.io/open-nt/nt6:latest). Built and pushed by
# .github/workflows/container.yml after each final release.
#
#   docker build --build-arg UBUNTU=24.04 --build-arg NT_VERSION=6.2.1 packaging/container
ARG UBUNTU=24.04
FROM ubuntu:${UBUNTU}

ARG NT_VERSION=latest
ARG NT_PACKAGES="libnt6-dev nt6-tools"

COPY install-nt6.sh /usr/local/sbin/install-nt6
RUN NT_VERSION="$NT_VERSION" NT_PACKAGES="$NT_PACKAGES" /usr/local/sbin/install-nt6

LABEL org.opencontainers.image.source="https://github.com/open-nt/Nt6" \
      org.opencontainers.image.description="Ubuntu with Nt 6 (libnt6-dev, nt6-tools), CMake, g++ and Ninja" \
      org.opencontainers.image.licenses="MIT"
