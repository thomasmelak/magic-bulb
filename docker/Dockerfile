# Build environment for the 1100D firmware add-on.
# Same toolchain as the GitHub Actions build (Ubuntu 24.04, arm-none-eabi GCC 13).
FROM ubuntu:24.04

RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      make gcc libc6-dev python3 python3-docutils zip \
      gcc-arm-none-eabi binutils-arm-none-eabi libnewlib-arm-none-eabi \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /src
CMD ["make", "-C", "platform/1100D.105", "-j4"]
